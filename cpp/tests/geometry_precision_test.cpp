#include "disa_converter/converter.hpp"
#include "disa_converter/footprint.hpp"
#include "../src/disa_geometry.hpp"
#include "../src/disa_face_geometry.hpp"
#include "../src/disa_symbol_geometry.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace disa_converter;
namespace {
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

template <typename Exception, typename Function>
void rejected(Function run, const char* message) {
  try { run(); }
  catch (const Exception&) { return; }
  throw std::runtime_error(message);
}

void rounding_cannot_destroy_edges_or_close_open_curves() {
  const std::array<Point2D, 2> preserved_edge{{{0, 0}, {0.00001, 0}}};
  detail::validate_target_polyline(preserved_edge);
  const std::array<Point2D, 2> short_edge{{{0, 0}, {0.0000001, 0}}};
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_target_polyline(short_edge); },
                                           "六位小数吞掉短边时必须失败");
  const std::array<Point2D, 3> open{{{0, 0}, {1, 0}, {0, 0.0000001}}};
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_target_polyline(open); },
                                           "舍入不能把开放首尾变成闭合");
  const std::array<Point2D, 3> point{{{0, 0}, {0, 0}, {0, 0}}};
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_target_polyline(point); },
                                           "闭合全零图形不能成功");
  detail::validate_target_circle(0.000001);
  rejected<detail::GeometryPrecisionLimit>([] { detail::validate_target_circle(0.0000001); },
                                           "圆半径舍入为零必须失败");
  require(format_s_expr_decimal(1.2345678) == "1.234568" &&
      format_s_expr_decimal(1.230000) == "1.23" && format_s_expr_decimal(-0.0000001) == "0",
      "六位格式器必须与量化共用舍入规则并去尾零和负零");
}

void polygon_rounding_must_preserve_topology() {
  const std::array<Point2D, 8> simple{{{0, 0}, {4, 0}, {4, 4}, {2, 4}, {2, 0.001}, {1, 2}, {0, 4}, {0, 0}}};
  detail::validate_simple_polygon(simple);
  auto touching = simple;
  touching[4].y = 0.00002;
  detail::validate_simple_polygon(touching);
  touching[4].y = 0.0000002;
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_simple_polygon(touching); },
      "舍入使非相邻边接触时必须失败，即使每条边仍有非零长度");
  const std::array<Point2D, 5> crossing{{{0, 0}, {3, 3}, {0, 3}, {3, 0}, {0, 0}}};
  rejected<std::runtime_error>([&] { detail::validate_simple_polygon(crossing); }, "源自交轮廓不得作为面发布");
}

void only_explicit_computed_loops_can_snap_their_seam() {
  DisaFootprintRecordSet records;
  records.line_segments.push_back({.id = "line", .start = {1, 0}, .end = {-1, 0}});
  records.arcs.push_back({.id = "arc", .center = {0, 0}, .radius = 1,
      .start_angle = 3.14159265358979323846, .end_angle = 2 * 3.14159265358979323846});
  records.polycurves.push_back({.id = "loop", .curves = {"line", "arc"}});
  records.polygons.push_back({.id = "face", .outline = "loop", .holes = {}});
  detail::DisaSymbolMaps maps;
  maps.line_segments.emplace("line", &records.line_segments.front());
  maps.arcs.emplace("arc", &records.arcs.front());
  maps.polycurves.emplace("loop", &records.polycurves.front());
  std::size_t work = detail::kGeometryMaxWork;
  const auto face = detail::sample_disa_face("face", records, maps, 4096, work);
  require(face.outline.front().x == face.outline.back().x && face.outline.front().y == face.outline.back().y,
      "明确Polygon闭环的计算末端残差应在误差界内吸附");
  const auto open = detail::sample_symbol_curve("loop", maps, 4096);
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_target_polyline(open); },
      "没有Polygon闭环身份时不能仅凭末端很近就关闭开放Polycurve");
  records.arcs.front().start_angle = 3.14159265358979323846;
  records.arcs.front().end_angle = 0;
  records.polycurves.front().curves = {"arc", "line"};
  work = detail::kGeometryMaxWork;
  const auto reversed = detail::sample_disa_face("face", records, maps, 4096, work);
  require(reversed.outline.front().x == -1 && reversed.outline.front().y == 0 &&
      reversed.outline.back().x == -1 && reversed.outline.back().y == 0,
      "首Arc末Line的闭环应移动计算首点，不能移动精确末端Line锚点");
  const auto reversed_open = detail::sample_symbol_curve("loop", maps, 4096);
  rejected<detail::GeometryPrecisionLimit>([&] { detail::validate_target_polyline(reversed_open); },
      "首Arc末Line的普通开放Polycurve仍不得因端点很近被关闭");
  std::vector<Point2D> outside_bound{{0, 0}, {1, 0}, {0, 1}, {1e-8, 0}};
  require(!detail::snap_computed_ring_endpoints(outside_bound, 1) && outside_bound.back().x == 1e-8,
      "超过机器误差界的真实短边不得被吸附");
}

void footprint_loops_need_source_endpoint_identity() {
  constexpr double pi = 3.14159265358979323846;
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "closure", .shapes = {"drawing"}});
  records.lines.push_back({.id = "drawing", .layer = "DocumentLayer", .shape = "loop", .width = 0.1});
  records.line_segments = {{.id = "line", .start = {1, 0}, .end = {-1, 0}},
      {.id = "tail", .start = {1, 0}, .end = {1, 0}},
      {.id = "short", .start = {1, 0}, .end = {1, 0.0000001}},
      {.id = "back", .start = {1, 0.0000001}, .end = {1, 0}}};
  records.arcs.push_back({.id = "arc", .center = {0, 0}, .radius = 1, .start_angle = pi, .end_angle = 2 * pi});
  records.polycurves = {{.id = "loop", .curves = {"line", "arc"}}, {.id = "nested-tail", .curves = {"tail"}}};
  const auto converted = [&] {
    std::vector<FootprintDiagnostic> diagnostics;
    const auto package = footprint_package_from_disa_records(records, diagnostics, 4096);
    require(!package.footprints.empty() && std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.severity == "blocking";
    }), "具有严格源闭环身份的计算残差不得误拒绝");
    const auto& lines = package.footprints.front().lines;
    require(!lines.empty() && lines.front().start.x == lines.back().end.x &&
        lines.front().start.y == lines.back().end.y, "证明闭环后必须在IR中严格闭合");
    return lines;
  };
  const auto precision_failure = [&] {
    std::vector<FootprintDiagnostic> diagnostics;
    footprint_package_from_disa_records(records, diagnostics, 4096);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.code == "TARGET_PRECISION_LIMIT";
    }), "没有闭环证据的开放微间隙、真实短边和点仍须精度阻断");
  };
  auto lines = converted();
  require(lines.back().end.x == 1 && lines.back().end.y == 0,
      "精确四分之一周端点证明闭合时仅移动计算末点");
  records.polycurves.front().curves = {"arc", "line"};
  records.arcs.front().end_angle = 0;
  lines = converted();
  require(lines.front().start.x == -1 && lines.front().start.y == 0,
      "反向遍历须移动计算首点，不能移动末端源Line锚点");

  records.arcs.front().start_angle = 0.5;
  records.arcs.front().end_angle = -2;
  records.arcs.push_back({.id = "other-arc", .center = {0, 0}, .radius = 1,
      .start_angle = -2, .end_angle = 0.5 - 2 * pi});
  records.polycurves.front().curves = {"arc", "other-arc"};
  converted();
  records.arcs.front().start_angle += 1e-15;
  precision_failure();

  records.polycurves.front().curves = {"line", "arc"};
  records.arcs.front().start_angle = pi;
  records.arcs.front().end_angle = 2 * pi;
  records.line_segments.front().start.y = 1e-16;
  precision_failure();
  records.line_segments.front().start.y = 0;
  records.arcs.front().end_angle -= 1e-10;
  precision_failure();
  records.arcs.front().end_angle = 2 * pi;
  records.arcs.front().center.x = 1e-17;
  precision_failure();
  records.arcs.front().center.x = 0;
  records.polycurves.front().curves = {"line", "arc", "short", "back"};
  precision_failure();
  records.polycurves.front().curves = {"tail"};
  std::vector<FootprintDiagnostic> dot_diagnostics;
  const auto dot = footprint_package_from_disa_records(records, dot_diagnostics, 4096);
  require(dot.footprints.front().lines.size() == 1 && dot.footprints.front().lines.front().dot_radius == 0.05,
      "正宽零长笔画应保留为实心圆盘");

  // 真实HC-49US源参数：末零长Line提供身份，末Arc存在约4e-16mm计算残差。
  records.arcs.front() = {.id = "arc", .center = {-3.1424626436344467, -0.0004431203996496805},
      .radius = 2.2500081999999915, .start_angle = 3.141395711906419, .end_angle = 4.709216828240725};
  records.line_segments.front().start = {-3.1496, -2.2504399999999998};
  records.line_segments.front().end = detail::circle_point(records.arcs.front().center,
      records.arcs.front().radius, records.arcs.front().start_angle);
  records.line_segments[1].start = records.line_segments[1].end = records.line_segments.front().start;
  records.polycurves.front().curves = {"line", "arc", "nested-tail"};
  converted();
  records.polycurves.front().curves = {"line", "arc"};
  precision_failure();
}

void natural_footprint_loops_remain_closed() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "natural-loops", .shapes = {"drawing"}});
  records.lines.push_back({.id = "drawing", .layer = "DocumentLayer", .shape = "circle", .width = 0.1});
  records.circles.push_back({.id = "circle", .center = {0.2, -0.3}, .radius = 2});
  records.ellipses.push_back({.id = "ellipse", .center = {0.2, -0.3}, .radius_x = 2, .radius_y = 1,
      .axis_x = {1, 1}});
  records.rectangles.push_back({.id = "rectangle", .position = {0.2, -0.3}, .width = 2, .height = 1,
      .rotation = 0.2});
  records.ngons.push_back({.id = "ngon", .center = {0.2, -0.3}, .radius = 2, .sides = 5});
  records.elliptic_arcs.push_back({.id = "full-ellipse", .center = {0.2, -0.3}, .radius_x = 2,
      .radius_y = 1, .axis_x = {1, 1}, .start_angle = 0, .end_angle = 6.28318530717958647692});
  records.polycurves.push_back({.id = "nested", .curves = {"ellipse"}});
  for (const auto* id : {"circle", "ellipse", "rectangle", "ngon", "full-ellipse"}) for (const bool nested : {false, true}) {
    records.polycurves.front().curves = {id};
    records.lines.front().shape = nested ? "nested" : id;
    std::vector<FootprintDiagnostic> diagnostics;
    const auto package = footprint_package_from_disa_records(records, diagnostics, 4096);
    require(!package.footprints.empty() && std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.severity == "blocking";
    }), "自然闭环及参数整周的椭圆弧须兼容直接及嵌套封装绘图");
    const auto& lines = package.footprints.front().lines;
    require(lines.size() >= 4 && lines.front().start.x == lines.back().end.x &&
        lines.front().start.y == lines.back().end.y, "自然闭环不得新增闭合边或保留计算裂缝");
  }
}

void computed_endpoint_collisions_are_rejected() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "collision", .shapes = {"g76"}});
  records.lines.push_back({.id = "g76", .layer = "DocumentLayer", .shape = "g75", .width = 0.1});
  // LED_TH-3mm真实g73/g74参数：双精度首尾相等，但80位参考仍有约6.98e-17mm间隙。
  records.arcs.push_back({.id = "g73", .center = {0.001229514983794965, -0.0002419521395331202},
      .radius = 1.9518381930328166, .start_angle = 0.5742414637684419, .end_angle = 5.709734906750849});
  records.line_segments.push_back({.id = "g74", .start = {1.6408399999999999, -1.05918},
      .end = {1.6400017999999998, 1.0599927999999998}});
  records.elliptic_arcs.push_back({.id = "elliptic", .center = records.arcs.front().center,
      .radius_x = records.arcs.front().radius, .radius_y = records.arcs.front().radius, .axis_x = {1, 0},
      .start_angle = records.arcs.front().start_angle, .end_angle = records.arcs.front().end_angle});
  records.polycurves.push_back({.id = "g75", .curves = {"g73", "g74"}});
  const auto check = [&](const char* reason = "计算端点发生碰撞") {
    std::vector<FootprintDiagnostic> diagnostics;
    const auto package = footprint_package_from_disa_records(records, diagnostics, 4096);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) {
      return d.code == "TARGET_PRECISION_LIMIT" && d.message.find(reason) != std::string::npos;
    }), "不能把Arc或EllipticArc的计算碰撞宣称为源闭环");
    require(package.footprints.empty() || package.footprints.front().lines.empty(),
        "计算闭环身份阻断不得留下伪成功线段");
  };
  check();
  records.polycurves.front().curves.front() = "elliptic";
  check();
  records.arcs.front().start_angle = records.elliptic_arcs.front().start_angle = 0;
  records.arcs.front().end_angle = records.elliptic_arcs.front().end_angle = 6.28318530717958647692 - 1e-13;
  for (const auto* id : {"g73", "elliptic"}) {
    records.lines.front().shape = id;
    // 近整周先由共有原角度校验阻断，尚未进入端点碰撞检查。
    check("源端角不能严格证明整周");
  }
}

void source_zero_lines_do_not_create_pseudo_edges() {
  DisaFootprintRecordSet records;
  records.line_segments = {{.id = "first", .start = {-1, 0}, .end = {-1, 0}},
      {.id = "middle", .start = {1, 0}, .end = {1, 0}},
      {.id = "line", .start = {1, 0}, .end = {2, 0}},
      {.id = "last", .start = {2, 0}, .end = {2, 0}},
      {.id = "offset-zero", .start = {2.0000000001, 0}, .end = {2.0000000001, 0}},
      {.id = "short", .start = {2, 0}, .end = {2.0000001, 0}},
      {.id = "disconnected", .start = {4, 0}, .end = {4, 0}}};
  records.arcs.push_back({.id = "arc", .center = {0, 0}, .radius = 1,
      .start_angle = 3.14159265358979323846, .end_angle = 2 * 3.14159265358979323846});
  records.polycurves = {{.id = "mixed", .curves = {"first", "arc", "inner", "line", "last", "last"}},
      {.id = "inner", .curves = {"middle", "middle"}},
      {.id = "only", .curves = {"middle", "inner", "middle"}},
      {.id = "offset-inner", .curves = {"offset-zero", "offset-zero"}},
      {.id = "exact-offset", .curves = {"line", "offset-zero"}},
      {.id = "nested-offset", .curves = {"line", "offset-inner"}},
      {.id = "tiny", .curves = {"line", "short"}},
      {.id = "broken", .curves = {"line", "disconnected"}}};
  detail::DisaSymbolMaps maps;
  for (const auto& line : records.line_segments) maps.line_segments.emplace(line.id, &line);
  for (const auto& arc : records.arcs) maps.arcs.emplace(arc.id, &arc);
  for (const auto& polycurve : records.polycurves) maps.polycurves.emplace(polycurve.id, &polycurve);
  const auto points = detail::sample_symbol_curve("mixed", maps, 4096);
  const auto arc = detail::sample_symbol_curve("arc", maps, 4096);
  require(points.size() == arc.size() + 1 && points.front().x == -1 && points.front().y == 0 &&
      points.back().x == 2 && points.back().y == 0, "源零长Line链仅保留首锚点，不得插入浮点伪短边");
  detail::validate_target_polyline(points);
  for (const auto* id : {"only", "middle", "tiny", "exact-offset", "nested-offset"}) {
    rejected<detail::GeometryPrecisionLimit>([&] {
      const auto rejected_points = detail::sample_symbol_curve(id, maps, 4096);
      detail::validate_target_polyline(rejected_points);
    },
        "全零长组合、独立点、真实短线及精确前端后的偏离源零点仍须精度阻断");
  }
  rejected<std::runtime_error>([&] { detail::sample_symbol_curve("broken", maps, 4096); },
      "零长Line不能掩盖源曲线断接");
  records.footprints.push_back({.id = "f", .name = "zero-lines", .shapes = {"drawing"}});
  records.lines.push_back({.id = "drawing", .layer = "DocumentLayer", .shape = "mixed", .width = 0.1});
  std::vector<FootprintDiagnostic> diagnostics;
  const auto package = footprint_package_from_disa_records(records, diagnostics, 4096);
  require(!package.footprints.empty() && std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  }) && package.footprints.front().lines.size() + 1 == points.size(),
      "封装组合曲线也须省略相同源零长Line链并保持实际分段数");
  for (const auto* id : {"exact-offset", "nested-offset"}) {
    records.lines.front().shape = id;
    diagnostics.clear();
    footprint_package_from_disa_records(records, diagnostics, 4096);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
      return diagnostic.code == "TARGET_PRECISION_LIMIT";
    }), "封装路径不能把固定连续性阈值当作省略偏离源零点的误差依据");
  }
}

void small_closed_beziers_keep_their_nonzero_trace() {
  const std::array<Point2D, 4> loop{{{0, 0}, {0.0006, 0}, {0, 0.0006}, {0, 0}}};
  const auto points = detail::sample_bezier(loop);
  require(points.size() >= 5, "闭合非点Bezier不能因小于弦误差预算直接变成单点或往返一条弦");
  require(points.front().x == points.back().x && points.front().y == points.back().y, "采样必须保留闭合");
  detail::validate_target_polyline(points);
  double twice_area = 0;
  for (std::size_t i = 1; i < points.size(); ++i)
    twice_area += points[i - 1].x * points[i].y - points[i].x * points[i - 1].y;
  require(twice_area != 0, "代表性小闭环必须保持非零面积");
  rejected<detail::GeometryResourceLimit>([&] { detail::sample_bezier(loop, 2); },
                                         "不足以保留闭环的预算必须失败");
}

void recursive_curves_share_work_and_remaining_segments() {
  DisaSymbolBezierRecord bezier{.id = "b", .points = {{0, 0}, {0.001, 0}, {0, 0.001}, {0, 0}}};
  std::size_t work = 100000;
  detail::sample_bezier(bezier.points, 4096, &work);
  const auto spent = 100000 - work;
  require(spent > 0, "采样必须消耗显式工作预算");
  DisaSymbolPolycurveRecord repeated{.id = "repeated", .curves = {"b", "b", "b"}};
  detail::DisaSymbolMaps maps;
  maps.beziers.emplace("b", &bezier);
  maps.polycurves.emplace("repeated", &repeated);
  work = 1 + 2 * (spent + 1);
  rejected<detail::GeometryResourceLimit>([&] { detail::sample_symbol_curve("repeated", maps, 4096, 0, &work); },
                                         "同一递归中的重复Bezier不能每次重置工作预算");

  DisaFootprintRecordSet records;
  records.line_segments = {{.id = "a", .start = {0, 0}, .end = {1, 0}},
      {.id = "b", .start = {1, 0}, .end = {2, 0}}, {.id = "c", .start = {2, 0}, .end = {3, 0}}};
  records.polycurves = {{.id = "outer", .curves = {"a", "inner"}}, {.id = "inner", .curves = {"b", "c"}}};
  for (const auto& line : records.line_segments) maps.line_segments.emplace(line.id, &line);
  for (const auto& poly : records.polycurves) maps.polycurves.emplace(poly.id, &poly);
  require(detail::sample_symbol_curve("outer", maps, 3).size() == 4, "精确预算边界必须成功");
  rejected<detail::GeometryResourceLimit>([&] { detail::sample_symbol_curve("outer", maps, 2); },
                                         "嵌套曲线必须扣除父级已用段数");
  records.footprints.push_back({.id = "f", .name = "nested", .shapes = {"line"}});
  records.lines.push_back({.id = "line", .layer = "DocumentLayer", .shape = "outer", .width = 0.1});
  std::vector<FootprintDiagnostic> diagnostics;
  footprint_package_from_disa_records(records, diagnostics, 2);
  require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
    return d.code == "RESOURCE_LIMIT_EXCEEDED";
  }), "DFOO嵌套曲线也必须共享剩余段数预算");
}

void conversion_reports_target_precision_separately() {
  const std::array<std::string, 3> geometry{
      "<Circle2D><ID>g</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>0.0000001</Radius></Circle2D>",
      "<NGON><ID>g</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>0.0000001</Radius>"
      "<Sides>5</Sides><Rotation>0</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>",
      "<LineSegment2D><ID>g</ID><StartPoint><X>0</X><Y>0</Y></StartPoint>"
      "<EndPoint><X>0.0000001</X><Y>0</Y></EndPoint></LineSegment2D>"};
  for (const auto& shape : geometry) {
    for (const bool footprint : {false, true}) {
      const auto object = footprint
          ? "<FootprintLine><ID>sh</ID><Depth>0</Depth><Layer>DocumentLayer</Layer><LineWidth>0.1</LineWidth>"
            "<Shape>g</Shape></FootprintLine><Footprint><ID>f</ID><Name>precision</Name><Purpose>Component</Purpose>"
            "<Shapes>sh</Shapes></Footprint>"
          : "<SymbolShape><ID>sh</ID><Shape>g</Shape></SymbolShape><Symbol><ID>s</ID><Name>precision</Name>"
            "<SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>";
      const auto source = "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" +
          shape + object + "</root>";
      const auto result = run_conversion({.input_name = footprint ? "precision.dfoo" : "precision.dsym",
          .input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym"}, source);
      require(!result.ok && result.artifacts.empty() && std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
          [](const auto& d) { return d.code == "TARGET_PRECISION_LIMIT"; }),
          "几何格式合法但目标舍入丢拓扑必须单列精度诊断且无产物");
    }
  }
}
}  // namespace

int main() {
  try {
    rounding_cannot_destroy_edges_or_close_open_curves();
    polygon_rounding_must_preserve_topology();
    only_explicit_computed_loops_can_snap_their_seam();
    footprint_loops_need_source_endpoint_identity();
    natural_footprint_loops_remain_closed();
    computed_endpoint_collisions_are_rejected();
    source_zero_lines_do_not_create_pseudo_edges();
    small_closed_beziers_keep_their_nonzero_trace();
    recursive_curves_share_work_and_remaining_segments();
    conversion_reports_target_precision_separately();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
