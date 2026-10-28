#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace disa_converter;
namespace {
void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

bool headed(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().value == head;
}

const SExprNode& child(const SExprNode& node, std::string_view head) {
  const auto found = std::find_if(node.items.begin(), node.items.end(),
      [&](const auto& item) { return headed(item, head); });
  require(found != node.items.end(), "目标缺少字段: " + std::string(head));
  return *found;
}

double number(const SExprNode& node, std::size_t index = 1) {
  return std::stod(node.items.at(index).value);
}

bool has(const DisaFootprintPackage& package, std::string_view code) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& d) {
    return d.severity == "blocking" && d.code == code;
  });
}

std::string document(std::string objects, std::string shapes = {}, bool pad = true) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + objects +
      "<Footprint><ID>f</ID><Name>fidelity</Name><Purpose>Component</Purpose>" +
      (pad ? "<Pad>p</Pad>" : "") + shapes + "</Footprint></root>";
}

std::string pad_objects(std::string drill = {}, std::string layer = "TopLayer",
                        std::string negative = {}, std::string type = "SMDPad") {
  return "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<PadShape><ID>shape</ID><Shape>c</Shape></PadShape><PadStack><ID>s</ID><Name>stack</Name>"
      "<PadStackType>" + type + "</PadStackType><LayerPadShape><Layer>" + layer +
      "</Layer><RegularPad>shape</RegularPad>" + negative + "</LayerPadShape>" + drill +
      "</PadStack><Pad><ID>p</ID><PadStack>s</PadStack><PadNumber>1</PadNumber>"
      "<Location><X>3</X><Y>4</Y></Location><Rotation>0.7853981633974483</Rotation></Pad>";
}

std::string drill(std::string positions, std::string extra = {}, std::string hole = "c") {
  return "<Drill><HoleShape>" + hole + "</HoleShape><Plated>true</Plated>" + positions + extra + "</Drill>";
}

SExprNode exported(const DisaFootprintPackage& package) {
  std::string error;
  for (const auto& d : package.diagnostics) error += d.code + ":" + d.message + "\n";
  require(!has_blocking_footprint_diagnostic(package), error);
  const auto output = export_gftp(package.ir);
  require(output.ok, "可表达的封装必须导出");
  return parse_s_expr_document(output.content).expressions.front();
}

void rectangle_coordinates_and_rotations() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "rectangle", .pads = {"p"}});
  records.pads.push_back({.id = "p", .location = {3, 4}, .number = "1", .pad_stack = "s",
                          .rotation = 0.7853981633974483});
  records.pad_stacks.push_back({.id = "s", .name = "s", .pad_stack_type = "SMDPad",
                                .layer_pad_shapes = {{.layer = "TopLayer", .regular_pad = "shape"}}});
  records.pad_shapes.push_back({.id = "shape", .shapes = {"r"}});
  records.rectangles.push_back({.id = "r", .position = {-1, 0.5}, .width = 2, .height = 1});
  for (const double rotation : {0.0, 1.5707963267948966}) {
    records.rectangles.front().rotation = rotation;
    DisaFootprintPackage package;
    package.ir = footprint_package_from_disa_records(records, package.diagnostics);
    const auto& layer = package.ir.footprints.front().pad_stacks.front().layer_shapes.front();
    require(layer.size.x == (rotation == 0 ? 2 : 1) && layer.size.y == (rotation == 0 ? 1 : 2),
            "直角旋转须交换宽高");
    require(std::abs(layer.offset.x - (rotation == 0 ? 0 : -0.5)) < 1e-12 &&
            std::abs(layer.offset.y - (rotation == 0 ? 0 : 1.5)) < 1e-12, "源左上角必须变为旋转后的真实中心");
    if (rotation != 0) {
      require(export_gftp(package.ir).ok, "共同层偏移须通过整体重基准保留");
      continue;
    }
    const auto target = exported(package);
    const auto& at = child(child(target, "pad"), "at");
    require(number(at) == 3 && number(at, 2) == -4 && number(at, 3) == 45,
            "焊盘旋转与局部偏移不得重复叠加到放置原点");
  }
  records.rectangles.front().position = {0, 0};
  records.rectangles.front().rotation = 0;
  for (const double pad_rotation : {0.0, 1.5707963267948966}) {
    records.pads.front().rotation = pad_rotation;
    DisaFootprintPackage package;
    package.ir = footprint_package_from_disa_records(records, package.diagnostics);
    const auto& center = package.ir.footprints.front().pad_stacks.front().layer_shapes.front().offset;
    const Point2D global{3 + std::cos(pad_rotation) * center.x - std::sin(pad_rotation) * center.y,
                         4 + std::sin(pad_rotation) * center.x + std::cos(pad_rotation) * center.y};
    require(std::abs(global.x - (pad_rotation == 0 ? 4 : 3.5)) < 1e-12 &&
            std::abs(global.y - (pad_rotation == 0 ? 3.5 : 5)) < 1e-12,
            "非对称矩形的真实中心必须按源原点和旋转独立还原");
    const auto output = export_gftp(package.ir);
    require(output.ok, "共同偏移与放置旋转须以原生位置保留");
    const auto native = parse_s_expr_document(output.content).expressions.front();
    const auto& native_at = child(child(native, "pad"), "at");
    require(std::abs(number(native_at) - global.x) < 0.000051 &&
            std::abs(number(native_at, 2) + global.y) < 0.000051,
            "目标共同中心必须与源局部几何独立变换一致");
  }
  records.rectangles.front().position = {-0.5, -1};
  records.rectangles.front().rotation = 1.5707963267948966;
  records.pads.front().rotation = 0;
  DisaFootprintPackage centered_quarter_turn;
  centered_quarter_turn.ir = footprint_package_from_disa_records(records, centered_quarter_turn.diagnostics);
  const auto quarter_target = exported(centered_quarter_turn);
  const auto& quarter_rectangle = child(child(child(quarter_target, "gpadstack"), "design_layer"), "regularpad").items.at(1);
  require(number(child(quarter_rectangle, "width")) == 1000000 &&
          number(child(quarter_rectangle, "height")) == 2000000,
          "居中矩形的90度局部旋转必须能以交换尺寸精确导出");
  records.rectangles.front().rotation = 0.5;
  DisaFootprintPackage blocked;
  blocked.ir = footprint_package_from_disa_records(records, blocked.diagnostics);
  require(!has_blocking_footprint_diagnostic(blocked) && export_gftp(blocked.ir).ok,
          "单一共轴矩形的局部旋转应合成到原生焊盘角度");
}

void preserves_negative_shapes_and_multiple_layers() {
  const auto positions = "<DrillArray><X>0</X><Y>0</Y></DrillArray>";
  const auto source = document(pad_objects(drill(positions), "MultipleLayer",
      "<ThermalPad>shape</ThermalPad><AntiPad>shape</AntiPad>", "ThroughPad"));
  const auto target = exported(parse_disa_footprint_package_xml(source));
  const auto& stack = child(target, "gpadstack");
  std::size_t layers = 0;
  for (const auto& item : stack.items) {
    if (!headed(item, "design_layer")) continue;
    ++layers;
    require(number(child(child(item, "theramlpad").items.at(1), "diameter")) == 2000000,
            "热焊盘须按真实目标拼写和尺寸保留");
    require(number(child(child(item, "antipad").items.at(1), "diameter")) == 2000000,
            "隔离形状须保留");
  }
  require(layers == 3, "MultipleLayer须包含顶层、默认内层、底层");
  auto optional = pad_objects({}, "TopLayer");
  optional.insert(optional.find("</PadStack>"), "<LayerPadShape><Layer>InnerLayer</Layer>"
      "<ThermalPad>shape</ThermalPad><AntiPad>shape</AntiPad></LayerPadShape>");
  const auto optional_source = parse_disa_footprint_package_xml(document(optional));
  require(!has_blocking_footprint_diagnostic(optional_source), "标准允许省略RegularPad，不能当成断链");
  const auto& negative_layer = optional_source.ir.footprints.front().pad_stacks.front().layer_shapes.back();
  require(!negative_layer.regular_present && negative_layer.thermal_pad && negative_layer.anti_pad,
          "IR必须保留纯负片层的真实定义");
  const auto no_regular = export_gftp(optional_source.ir);
  require(!no_regular.ok && no_regular.diagnostics.front().code == "TARGET_SEMANTICS_UNCONFIRMED",
          "尚缺原生regularpad none样例时不得凭类推成功");
}

void rejects_lossy_holes() {
  const std::string origin = "<DrillArray><X>0</X><Y>0</Y></DrillArray>";
  const auto check = [&](std::string hole, std::string code) {
    const auto package = parse_disa_footprint_package_xml(document(pad_objects(hole, "TopLayer", {}, "ThroughPad")));
    const auto output = export_gftp(package.ir);
    const bool rejected = !output.ok && std::any_of(output.diagnostics.begin(), output.diagnostics.end(),
        [&](const auto& item) { return item.code == code; });
    require(has(package, code) || rejected,
            "孔语义不能近似后成功: " + code);
  };
  check(drill({}), "INVALID_DISA_CARDINALITY");
  check(drill(origin + origin), "TARGET_SEMANTICS_UNCONFIRMED");
  exported(parse_disa_footprint_package_xml(document(pad_objects(
      drill("<DrillArray><X>0.0001</X><Y>0</Y></DrillArray>"), "TopLayer", {}, "ThroughPad"))));
  exported(parse_disa_footprint_package_xml(document(pad_objects(
      drill("<DrillArray><X>0.0011</X><Y>0</Y></DrillArray>"), "TopLayer", {}, "ThroughPad"))));
  exported(parse_disa_footprint_package_xml(document(pad_objects(drill(origin,
      "<HoleTolerance><X>0.1</X><Y>0</Y></HoleTolerance>"), "TopLayer", {}, "ThroughPad"))));
  exported(parse_disa_footprint_package_xml(document(pad_objects(drill(origin,
      "<DrillFigure><DrillFigureType>Triangle</DrillFigureType><Characters>A</Characters>"
      "<Width>1</Width><Height>1</Height></DrillFigure>"), "TopLayer", {}, "ThroughPad"))));
  auto none = document(pad_objects(drill(origin, "<DrillFigure><DrillFigureType>None</DrillFigureType>"
      "<Characters></Characters><Width>1</Width><Height>1</Height></DrillFigure>"), "TopLayer", {}, "ThroughPad"));
  exported(parse_disa_footprint_package_xml(none));
  const auto rectangle = "<Rectangle><ID>hole</ID><Position><X>0</X><Y>0</Y></Position>"
      "<Width>1</Width><Height>0.5</Height><Rotation>0</Rotation></Rectangle>";
  const auto rectangular = parse_disa_footprint_package_xml(document(
      rectangle + pad_objects(drill(origin, {}, "hole"), "TopLayer", {}, "ThroughPad")));
  const auto native = exported(rectangular);
  const auto& stack = child(native, "gpadstack");
  const auto& hole = child(stack, "drill");
  require(child(stack, "type").items.at(1).value == "slot" && number(child(hole, "type")) == 3,
          "真矩形孔必须使用已取证的slot/type3，不得替换成长圆槽孔");
  require(number(child(hole, "size")) == 1000000 && number(child(hole, "size"), 2) == 500000,
          "矩形孔必须保留两轴真实尺寸");
}

void preserves_regions_and_visibility() {
  for (const auto* type : {"Fill", "Keepin"}) {
    const auto source = document(
        "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
        "<Polygon2D><ID>poly</ID><Outline>c</Outline></Polygon2D><FootprintRegion><ID>region</ID>"
        "<Depth>0</Depth><Layer>TopLayer</Layer><RegionType>" + std::string(type) +
        "</RegionType><Shape>poly</Shape></FootprintRegion>", "<Shapes>region</Shapes>", false);
    const auto native = exported(parse_disa_footprint_package_xml(source));
    if (std::string_view(type) == "Fill")
      require(headed(child(native, "zone"), "zone"), "Fill必须输出真实填充面");
    else
      require(headed(child(native, "fp_line"), "fp_line") &&
          std::none_of(native.items.begin(), native.items.end(), [](const auto& item) {
            return headed(item, "zone") || headed(item, "keepout");
          }), "Keepin必须保持中性边界并以property承载规则，不得填实或反转");
  }
  FootprintIR footprint{.id = "f", .name = "hidden"};
  footprint.attributes.push_back({.key = "Name", .value = "secret label",
      .text = {.value = "secret label", .hidden = true}, .value_visible = false});
  const auto output = export_gftp({.footprints = {footprint}});
  require(output.ok, "原生hide可表达隐藏属性");
  const auto target = parse_s_expr_document(output.content).expressions.front();
  bool hidden = false;
  for (const auto& item : target.items) {
    if (!headed(item, "fp_text") || item.items.at(1).value != "value") continue;
    require(item.items.at(2).value == "secret label", "隐藏文字内容仍须完整保留");
    hidden = std::any_of(item.items.begin(), item.items.end(), [](const auto& field) {
      return !field.is_list() && field.value == "hide";
    });
  }
  require(hidden, "隐藏属性必须有原生hide原子");
}

void curve_budget_is_reported_as_resource_limit() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "curve", .shapes = {"line"}});
  records.lines.push_back({.id = "line", .layer = "TopSilkscreenLayer", .shape = "c", .width = 0.1});
  records.circles.push_back({.id = "c", .center = {0, 0}, .radius = 100});
  DisaFootprintPackage package;
  package.ir = footprint_package_from_disa_records(records, package.diagnostics, 8);
  require(has(package, "RESOURCE_LIMIT_EXCEEDED"), "预算不足须区分于非法几何");
}

void supports_standard_drawing_curves() {
  const std::string center = "<CenterPoint><X>0</X><Y>0</Y></CenterPoint>";
  const std::string ellipse = "<Ellipse2D><ID>geometry</ID>" + center +
      "<AxisX><X>1</X><Y>0</Y></AxisX><RadiusX>2</RadiusX><RadiusY>1</RadiusY></Ellipse2D>";
  const std::string bezier = "<BezierCurve2D><ID>geometry</ID><ControlPoint><X>0</X><Y>0</Y></ControlPoint>"
      "<ControlPoint><X>1</X><Y>1</Y></ControlPoint><ControlPoint><X>2</X><Y>0</Y></ControlPoint></BezierCurve2D>";
  const std::string elliptic_arc = "<EllipticArc2D><ID>geometry</ID>" + center +
      "<AxisX><X>1</X><Y>0</Y></AxisX><RadiusX>2</RadiusX><RadiusY>1</RadiusY>"
      "<StartAngle>0</StartAngle><EndAngle>3.141592653589793</EndAngle></EllipticArc2D>";
  const std::string ngon = "<NGON><ID>geometry</ID>" + center +
      "<Radius>2</Radius><Sides>5</Sides><Rotation>0</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>";
  for (const auto& [kind, geometry] : {std::pair{"ellipse", ellipse}, std::pair{"bezier", bezier},
                                      std::pair{"elliptic_arc", elliptic_arc}, std::pair{"ngon", ngon}}) {
    const bool open_curve = std::string_view(kind) == "bezier" || std::string_view(kind) == "elliptic_arc";
    const auto reference = open_curve ? "outer" : "geometry";
    const std::string nested = open_curve ? "<Polycurve2D><ID>inner</ID><Curve>geometry</Curve></Polycurve2D>"
        "<Polycurve2D><ID>outer</ID><Curve>inner</Curve></Polycurve2D>" : "";
    const auto source = document(geometry + nested + "<FootprintLine><ID>line</ID><Depth>0</Depth>"
        "<Layer>TopSilkscreenLayer</Layer><LineWidth>0.1</LineWidth><Shape>" + reference + "</Shape></FootprintLine>",
        "<Shapes>line</Shapes>", false);
    const auto output = exported(parse_disa_footprint_package_xml(source));
    std::size_t segments = 0;
    for (const auto& line : output.items) {
      if (!headed(line, "fp_line")) continue;
      ++segments;
      const auto& start = child(line, "start");
      const auto& end = child(line, "end");
      const auto x = (number(start) + number(end)) / 2;
      const auto y = -(number(start, 2) + number(end, 2)) / 2;
      if (std::string_view(kind) == "ellipse" || std::string_view(kind) == "elliptic_arc") {
        const auto angle = std::atan2(y, x / 2);
        require(std::hypot(x - 2 * std::cos(angle), y - std::sin(angle)) <= 0.001,
                "导出后的椭圆弦误差必须包含舍入且不超过0.001mm");
      } else if (std::string_view(kind) == "bezier") {
        require(std::abs(y - (x - x * x / 2)) <= 0.001, "贝塞尔弦误差必须不超过0.001mm");
      }
    }
    require(segments > 1 && segments <= 4096, "图形必须生成有效且有界的线段");
    if (std::string_view(kind) == "ngon") require(segments == 5, "NGON必须精确保留五条闭合边");
  }
}
}  // namespace

int main() {
  try {
    rectangle_coordinates_and_rotations();
    preserves_negative_shapes_and_multiple_layers();
    rejects_lossy_holes();
    preserves_regions_and_visibility();
    curve_budget_is_reported_as_resource_limit();
    supports_standard_drawing_curves();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
