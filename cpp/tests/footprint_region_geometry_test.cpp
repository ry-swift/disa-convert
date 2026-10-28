#include "../src/footprint_region_geometry.hpp"
#include "../src/disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace disa_converter;
using namespace disa_converter::detail;
namespace {
struct FillCase {
  const char* source;
  const char* subclass_class;
  const char* subclass_layer;
  const char* class_description;
  const char* layer_description;
};
constexpr FillCase fill_cases[]{
    {"TopLayer", "4", "0", "Etch", "TOP"},
    {"TopPasteMaskLayer", "7", "195", "Package Geometry", "Pastemask_Top"},
    {"TopAssemblyLayer", "7", "209", "", "Assembly_Top"},
    {"TopSilkscreenLayer", "7", "197", "Package Geometry", "Silkscreen_Top"},
    {"BottomSilkscreenLayer", "7", "196", "Package Geometry", "Silkscreen_Bottom"}};
constexpr const char* polygon_fill_layers[]{"PinSolderingLayer", "DocumentLayer", "ComponentBodyLayer",
    "MultipleLayer", "TopSolderMaskLayer", "BottomSolderMaskLayer"};
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
std::vector<Point2D> box(double x0, double y0, double x1, double y1) {
  return {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}, {x0, y0}};
}
double area(const std::vector<Point2D>& ring) {
  double sum = 0;
  for (std::size_t i = 1; i < ring.size(); ++i)
    sum += ring[i - 1].x * ring[i].y - ring[i].x * ring[i - 1].y;
  return std::abs(sum) / 2;
}
template <typename Error, typename Action> void rejects(Action action, const char* message) {
  try { action(); } catch (const Error&) { return; }
  throw std::runtime_error(message);
}
const SExprNode& child(const SExprNode& node, const std::string& key) {
  const auto found = std::find_if(node.items.begin(), node.items.end(), [&](const auto& item) {
    return item.is_list() && !item.items.empty() && item.items[0].value == key;
  });
  require(found != node.items.end(), "原生区域缺少字段");
  return *found;
}
void verify_fill(const SExprNode& node, const FillCase& expected) {
  require(node.items[0].value == "zone", "Fill必须输出原生填充区");
  require(child(node, "type").items[1].value == "static" &&
          child(node, "fill").items[1].value == "yes", "Fill须保持静态实心填充语义");
  const auto& subclass = child(node, "subclass");
  const auto& description = child(node, "subclass_des");
  require(subclass.items[1].value == expected.subclass_class &&
          subclass.items[2].value == expected.subclass_layer &&
          description.items[1].value == expected.class_description &&
          description.items[2].value == expected.layer_description,
          "填充区须保留完整原生层身份");
}
std::vector<Point2D> polygon_fill_outline(const SExprNode& node, const char* layer) {
  require(node.items[0].value == "fp_poly" && child(node, "layer").items[1].value == layer &&
      child(node, "fill").items[1].value == "yes", "多边形Fill必须保留源层名与实心多边形");
  const auto& stroke = child(node, "stroke");
  require(child(stroke, "width").items[1].value == "0" &&
      child(stroke, "type").items[1].value == "solid", "实心多边形不能增加轮廓宽度");
  require(std::none_of(node.items.begin(), node.items.end(), [](const auto& item) {
    return item.is_list() && !item.items.empty() && item.items[0].value == "subclass";
  }), "多边形Fill不能套用其它层编号");
  const auto& points = child(node, "pts");
  require(points.items.size() >= 4, "实心多边形至少需要三个顶点");
  std::vector<Point2D> outline;
  for (std::size_t i = 1; i < points.items.size(); ++i)
    outline.push_back({std::stod(points.items[i].items[1].value), -std::stod(points.items[i].items[2].value)});
  outline.push_back(outline.front());
  return outline;
}
bool inside(Point2D point, const std::vector<Point2D>& ring) {
  bool yes = false;
  for (std::size_t i = 1; i < ring.size(); ++i) {
    const auto a = ring[i - 1], b = ring[i];
    if ((a.y > point.y) != (b.y > point.y) &&
        point.x < a.x + (point.y - a.y) * (b.x - a.x) / (b.y - a.y)) yes = !yes;
  }
  return yes;
}

void decomposes_real_holes_without_filling_them() {
  DisaFaceGeometry face{.outline = box(0, 0, 10, 10),
      .holes = {box(2, 2, 4, 4), {{6, 2}, {8, 3}, {7, 6}, {6, 2}}}};
  std::size_t work = kGeometryMaxWork;
  validate_disa_face(face, work);
  const auto pieces = decompose_disa_face(face, 4096, work);
  double total = 0;
  for (const auto& piece : pieces) {
    total += area(piece);
    require(!inside({3.1, 3.2}, piece) && !inside({7.1, 3.1}, piece), "内洞不得被分片重新填实");
  }
  require(std::abs(total - 92.5) < 1e-9 && pieces.size() > 1, "分解须完整保留外环减洞的面积");
  std::reverse(face.outline.begin(), face.outline.end());
  std::reverse(face.holes.front().begin(), face.holes.front().end());
  work = kGeometryMaxWork;
  validate_disa_face(face, work);
  double reversed_area = 0;
  for (const auto& piece : decompose_disa_face(face, 4096, work)) reversed_area += area(piece);
  require(std::abs(reversed_area - total) < 1e-9, "面方向不能改变洞的减法语义");
  work = kGeometryMaxWork;
  rejects<GeometryResourceLimit>([&] { (void)decompose_disa_face(face, 2, work); }, "分片必须受输出分段预算约束");
}

void rejects_grid_coordinate_and_span_overflow() {
  for (const auto extent : {1.0e13, 1600.0}) {
    DisaFaceGeometry face{.outline = box(-extent, -10, extent, 10), .holes = {box(-1, -1, 1, 1)}};
    std::size_t work = kGeometryMaxWork;
    try { (void)decompose_disa_face(face, 4096, work); }
    catch (const GeometryPrecisionLimit& error) {
      const auto expected = extent == 1.0e13 ? "几何坐标超出" : "面分解跨度";
      if (std::string(error.what()).find(expected) == std::string::npos) throw;
      continue;
    }
    throw std::runtime_error("量化坐标或相对跨度越界必须拒绝，不能发生整数溢出");
  }
}

void validates_holes_before_and_after_quantization() {
  for (const auto& holes : std::vector<std::vector<std::vector<Point2D>>>{
      {box(-1, 2, 2, 4)}, {box(0, 2, 2, 4)},
      {box(2, 2, 5, 5), box(4, 3, 7, 6)}, {box(2, 2, 6, 6), box(3, 3, 4, 4)}}) {
    DisaFaceGeometry face{.outline = box(0, 0, 10, 10), .holes = holes};
    std::size_t work = kGeometryMaxWork;
    rejects<std::runtime_error>([&] { validate_disa_face(face, work); }, "洞外置、接触、相交或嵌套不能放行");
  }
  DisaFaceGeometry precision{.outline = box(0, 0, 10, 10), .holes = {box(0.0000004, 2, 2, 4)}};
  std::size_t work = kGeometryMaxWork;
  rejects<GeometryPrecisionLimit>([&] { validate_disa_face(precision, work); }, "量化导致洞接触外环须给出精度诊断");
  work = 1;
  rejects<GeometryResourceLimit>([&] { validate_disa_face(precision, work); }, "拓扑验证必须共享受控工作预算");
}

void preserves_narrow_holes_and_walls_at_large_coordinates() {
  const double origin = 100000000;
  DisaFaceGeometry face{.outline = box(origin, 0, origin + 10, 10),
      .holes = {box(origin + 2.0000004, 2, origin + 2.0000006, 4)}};
  std::size_t work = kGeometryMaxWork;
  validate_disa_face(face, work);
  const auto pieces = decompose_disa_face(face, 4096, work);
  require(!pieces.empty(), "近重合X跨越不同量化网格时仍须保留窄孔");
  for (const auto& piece : pieces)
    require(!inside({origin + 2.0000005, 3}, piece), "不能按绝对坐标epsilon合并窄孔两侧X");
  face = {.outline = box(0, 0, 10, 10), .holes = {box(0.0000006, 0.0000006, 9.9999994, 9.9999994)}};
  work = kGeometryMaxWork;
  validate_disa_face(face, work);
  double total = 0;
  for (const auto& piece : decompose_disa_face(face, 4096, work)) total += area(piece);
  require(std::abs(total - (100 - 9.999998 * 9.999998)) < 1e-9,
          "窄壁分片与共享交点量化不能吞掉仍可表达的边壁");
}

void exports_fill_and_keepin_as_distinct_native_geometry() {
  DisaFootprintRecordSet records;
  records.circles.push_back({.id = "circle", .center = {2, 3}, .radius = 1});
  records.polygons.push_back({.id = "face", .outline = "circle", .holes = {}});
  DisaSymbolMaps maps;
  maps.circles.emplace("circle", &records.circles.front());
  for (const auto& expected : fill_cases) {
    DisaFootprintRegionRecord region{.id = "r", .uuid = std::nullopt, .layer = expected.source,
        .region_type = "Fill", .shape = "face", .prohibited_options = {}};
    std::vector<FootprintDiagnostic> errors;
    std::size_t identity_bytes = 0;
    const auto projected = project_footprint_regions(region, records, maps, "sample", errors, 4096, identity_bytes);
    require(projected.size() == 1 && projected.front().shape == "Circle", "无孔圆填充应保留精确原生圆");
    const auto native = gftp_region_to_nodes(projected.front());
    require(native.size() == 1, "无孔圆填充只能生成一个原生区域");
    verify_fill(native.front(), expected);
    const auto& boundary = child(native.front(), "boundary");
    require(child(boundary, "shape").items[1].value == "Circle" &&
            child(child(boundary, "parameters"), "at").items[2].value == "-3" &&
            child(child(boundary, "arc"), "radius").items[1].value == "1",
            "各Fill层须保留原生圆、真实半径和Y翻转");
  }
  DisaFootprintRegionRecord region{.id = "r", .uuid = std::nullopt, .layer = "DocumentLayer", .region_type = "Keepin",
      .shape = "face", .prohibited_options = {"Pad", "Text"}};
  std::vector<FootprintDiagnostic> errors;
  std::size_t identity_bytes = 0;
  const auto projected = project_footprint_regions(region, records, maps, "sample", errors, 4096, identity_bytes);
  require(projected.size() == 1, "Keepin须保留可绑定的真实边界");
  const auto native = gftp_region_to_nodes(projected.front());
  require(native.size() >= 4, "Keepin圆边界必须有完整的有界几何");
  for (const auto& node : native)
    require(node.items[0].value == "fp_line" && child(node, "layer").items[1].value == "DocumentLayer",
            "Keepin不能变成相反keepout或实心fill，且不能丢层名");
}

void exports_silkscreen_holes_through_direct_ir() {
  DisaFootprintRecordSet records;
  records.rectangles.push_back({.id = "outer", .position = {0, 10}, .width = 10, .height = 10});
  records.rectangles.push_back({.id = "hole", .position = {2, 4}, .width = 2, .height = 2});
  records.polygons.push_back({.id = "face", .outline = "outer", .holes = {"hole"}});
  DisaSymbolMaps maps;
  for (const auto& rectangle : records.rectangles) maps.rectangles.emplace(rectangle.id, &rectangle);
  for (const auto& expected : fill_cases) {
    if (std::string_view(expected.source).find("Silkscreen") == std::string_view::npos) continue;
    DisaFootprintRegionRecord region{.id = "r", .uuid = std::nullopt, .layer = expected.source,
        .region_type = "Fill", .shape = "face", .prohibited_options = {}};
    std::vector<FootprintDiagnostic> errors;
    std::size_t identity_bytes = 0;
    auto pieces = project_footprint_regions(region, records, maps, "silk-hole", errors, 4096, identity_bytes);
    require(errors.empty() && pieces.size() > 1 && identity_bytes > 0, "丝印面洞须生成受预算约束的实际分片");
    double total = 0;
    for (const auto& piece : pieces) {
      total += area(piece.outline);
      require(!inside({3.1, 3.2}, piece.outline), "丝印Fill不得填平源孔洞");
    }
    require(std::abs(total - 96) < 1e-9, "丝印Fill须完整保留面洞面积");
    FootprintPackageIR package;
    package.footprints.push_back({.name = "silk-hole", .keepouts = std::move(pieces)});
    const auto exported = export_gftp(package);
    require(exported.ok, "直接IR导出必须支持新丝印Fill层");
    const auto target = parse_s_expr_document(exported.content).expressions.front();
    std::size_t zones = 0;
    for (const auto& node : target.items)
      if (node.is_list() && !node.items.empty() && node.items[0].value == "zone") {
        verify_fill(node, expected);
        ++zones;
      }
    require(zones == package.footprints.front().keepouts.size(), "直接IR不得漏掉丝印面洞分片");
    package.footprints.front().keepouts.front().prohibited_options = {"Route"};
    const auto invalid_rule = export_gftp(package);
    require(!invalid_rule.ok && invalid_rule.content.empty() &&
            invalid_rule.diagnostics.front().code == "INVALID_FOOTPRINT_GEOMETRY",
            "直接IR的Fill不能丢弃禁止项后冒充成功");
    package.footprints.front().keepouts.front().prohibited_options.clear();
    package.footprints.front().keepouts.front().layer = "UnsupportedFillLayer";
    const auto unknown = export_gftp(package);
    require(!unknown.ok && unknown.content.empty(), "缺少目标身份的Fill层不能套用丝印映射");
  }
}

void exports_named_layer_fills_with_holes_and_circles() {
  DisaFootprintRecordSet records;
  records.rectangles.push_back({.id = "outer", .position = {0, 10}, .width = 10, .height = 10});
  records.rectangles.push_back({.id = "hole", .position = {2, 4}, .width = 2, .height = 2});
  records.circles.push_back({.id = "circle", .center = {2, 3}, .radius = 1});
  records.polygons.push_back({.id = "face", .outline = "outer", .holes = {"hole"}});
  records.polygons.push_back({.id = "round-face", .outline = "circle", .holes = {}});
  DisaSymbolMaps maps;
  for (const auto& rectangle : records.rectangles) maps.rectangles.emplace(rectangle.id, &rectangle);
  maps.circles.emplace("circle", &records.circles.front());
  for (const auto* layer : polygon_fill_layers) {
    DisaFootprintRegionRecord region{.id = "r", .uuid = std::nullopt, .layer = layer,
        .region_type = "Fill", .shape = "face", .prohibited_options = {}};
    std::vector<FootprintDiagnostic> errors;
    std::size_t identity_bytes = 0;
    const auto pieces = project_footprint_regions(region, records, maps, "named-hole", errors, 4096, identity_bytes);
    require(errors.empty() && pieces.size() > 1 && identity_bytes > 0, "多边形Fill面洞须完整分片并计入预算");
    double total = 0;
    for (const auto& piece : pieces) {
      const auto native = gftp_region_to_nodes(piece);
      require(native.size() == 1 && child(native.front(), "tstamp").items[1].value == *piece.source_stamp,
              "每片Fill必须保留对应来源标识");
      const auto outline = polygon_fill_outline(native.front(), layer);
      total += area(outline);
      require(!inside({3.1, 3.2}, outline), "多边形Fill不能将孔洞填实");
    }
    require(std::abs(total - 96) < 1e-9, "多边形Fill须保留完整面洞面积");
    region.shape = "round-face";
    const auto round = project_footprint_regions(region, records, maps, "named-circle", errors, 4096, identity_bytes);
    require(!round.empty() && std::all_of(round.begin(), round.end(), [](const auto& piece) {
      return piece.shape == "Polygon";
    }), "源层名圆Fill必须按请求预算投影为多边形");
    FootprintKeepoutIR direct{.id = "circle", .layer = layer, .shape = "Circle", .center = {2, 3},
        .radius = 1, .region_type = "Fill"};
    FootprintPackageIR package;
    package.footprints.push_back({.name = "direct-circle", .keepouts = {direct}});
    const auto exported = export_gftp(package);
    require(exported.ok, "直接IR圆形Fill须可完整导出");
    const auto target = parse_s_expr_document(exported.content).expressions.front();
    const auto outline = polygon_fill_outline(child(target, "fp_poly"), layer);
    require(outline.front().x == 3 && outline.front().y == 3 && std::abs(area(outline) - 3.141592653589793) < 0.01,
            "直接IR圆形Fill须保持真实中心、Y翻转及有界轮廓");
    errors.clear();
    require(project_footprint_regions(region, records, maps, "limited", errors, 3, identity_bytes).empty() &&
        !errors.empty() && errors.front().code == "RESOURCE_LIMIT_EXCEEDED", "圆Fill不得绕过请求分段预算");
  }
}

void supports_mixed_curve_donut_and_line_stroke_faces() {
  DisaFootprintRecordSet records;
  records.arcs.push_back({.id = "arc", .center = {0, 0}, .radius = 1,
      .start_angle = 0, .end_angle = 3.14159265358979323846});
  records.line_segments.push_back({.id = "line", .start = {-1, 0}, .end = {1, 0}});
  records.polycurves.push_back({.id = "loop", .curves = {"arc", "line"}});
  records.polygons.push_back({.id = "face", .outline = "loop", .holes = {}});
  records.donuts.push_back({.id = "donut", .center = {0, 0}, .inner_radius = 1, .outer_radius = 2});
  records.strokes.push_back({.id = "stroke", .curve = "line", .width = 1});
  DisaSymbolMaps maps;
  maps.arcs.emplace("arc", &records.arcs.front());
  maps.line_segments.emplace("line", &records.line_segments.front());
  maps.polycurves.emplace("loop", &records.polycurves.front());
  std::size_t work = kGeometryMaxWork;
  const auto mixed = sample_disa_face("face", records, maps, 4096, work);
  require(mixed.approximated && std::abs(area(mixed.outline) - 3.14159265358979323846 / 2) < 0.01,
          "混合圆弧与直线闭合区域必须得到实际面");
  work = kGeometryMaxWork;
  const auto donut = sample_disa_face("donut", records, maps, 4096, work);
  double donut_area = 0;
  for (const auto& piece : decompose_disa_face(donut, 4096, work)) {
    donut_area += area(piece);
    require(!inside({0.01, 0.02}, piece), "Donut内环不能填实");
  }
  require(std::abs(donut_area - 3 * 3.14159265358979323846) < 0.03, "Donut必须保留外圆减内圆");
  work = kGeometryMaxWork;
  const auto stroke = sample_disa_face("stroke", records, maps, 4096, work);
  require(std::abs(area(stroke.outline) - (2 + 3.14159265358979323846 / 4)) < 0.01,
          "直线Stroke须保留胶囊面，而非中心线");
}

void rejects_identity_amplification_before_fragment_copies() {
  DisaFootprintRecordSet records;
  records.donuts.push_back({.id = "donut", .center = {0, 0}, .inner_radius = 1, .outer_radius = 2});
  DisaSymbolMaps maps;
  for (const auto* type : {"Fill", "Keepin"}) {
    DisaFootprintRegionRecord region{.id = std::string(1024U * 1024U, 'x'), .uuid = std::nullopt,
        .layer = "TopLayer", .region_type = type, .shape = "donut", .prohibited_options = {}};
    std::vector<FootprintDiagnostic> errors;
    std::size_t identity_bytes = 0;
    const auto projected = project_footprint_regions(region, records, maps, "sample", errors, 4096, identity_bytes);
    require(projected.empty() && identity_bytes == 0 &&
        std::any_of(errors.begin(), errors.end(), [](const auto& error) {
          return error.severity == "blocking" && error.code == "RESOURCE_LIMIT_EXCEEDED";
        }), "长ID乘分片或Keepin边数必须在复制前拒绝，不能留下部分预算或产物");
  }
  records.circles.push_back({.id = "circle", .center = {0, 0}, .radius = 1});
  records.polygons.push_back({.id = "face", .outline = "circle", .holes = {}});
  maps.circles.emplace("circle", &records.circles.front());
  DisaFootprintRegionRecord region{.id = "r", .uuid = std::nullopt, .layer = "TopLayer",
      .region_type = "Fill", .shape = "face", .prohibited_options = {}};
  std::size_t identity_bytes = 128U * 1024U * 1024U - 1;
  const auto before = identity_bytes;
  std::vector<FootprintDiagnostic> errors;
  require(project_footprint_regions(region, records, maps, "sample", errors, 4096, identity_bytes).empty() &&
      identity_bytes == before && errors.front().code == "RESOURCE_LIMIT_EXCEEDED",
      "区域身份预算必须延续前一封装累计值，不能逐对象重置");
}
}  // namespace
int main() {
  try {
    decomposes_real_holes_without_filling_them();
    rejects_grid_coordinate_and_span_overflow();
    validates_holes_before_and_after_quantization();
    preserves_narrow_holes_and_walls_at_large_coordinates();
    exports_fill_and_keepin_as_distinct_native_geometry();
    exports_silkscreen_holes_through_direct_ir();
    exports_named_layer_fills_with_holes_and_circles();
    supports_mixed_curve_donut_and_line_stroke_faces();
    rejects_identity_amplification_before_fragment_copies();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
