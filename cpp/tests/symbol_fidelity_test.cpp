#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
constexpr double pi = 3.14159265358979323846;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
std::string point(std::string name, double x, double y) {
  return "<" + name + "><X>" + std::to_string(x) + "</X><Y>" + std::to_string(y) + "</Y></" + name + ">";
}
std::string root(const std::string& contents) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + contents + "</root>";
}
std::string source(const std::string& geometry, const std::string& style = {}) {
  return root(geometry + "<SymbolShape><ID>sh</ID><Shape>g</Shape>" + style + "</SymbolShape>"
      "<Symbol><ID>s</ID><Name>fidelity</Name><SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>");
}
CliResult convert(const std::string& text, std::size_t segments = 4096) {
  ConversionRequest request{};
  request.input_name = "fidelity.dsym";
  request.input_format = "disa-xml-dsym";
  request.max_curve_segments = segments;
  return run_conversion(request, text);
}
bool diagnosed(const CliResult& result, std::string_view code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
const SExprNode* find(const SExprNode& node, std::string_view key) {
  if (!node.is_list()) return nullptr;
  if (!node.items.empty() && node.items[0].value == key) return &node;
  for (const auto& child : node.items) if (const auto* found = find(child, key)) return found;
  return nullptr;
}
std::vector<Point2D> points(const CliResult& result) {
  require(result.ok && result.artifacts.size() == 1, "标准几何应成功");
  const auto tree = parse_s_expr_document(result.artifacts[0].content);
  const auto* polyline = find(tree.expressions[0], "polyline");
  require(polyline != nullptr, "应输出现有目标折线节点");
  const auto* pts = find(*polyline, "pts");
  require(pts != nullptr, "折线缺少顶点");
  std::vector<Point2D> out;
  for (std::size_t i = 1; i < pts->items.size(); ++i)
    out.push_back({std::stod(pts->items[i].items[1].value), std::stod(pts->items[i].items[2].value)});
  return out;
}
double distance(Point2D p, Point2D a, Point2D b) {
  const auto dx = b.x - a.x, dy = b.y - a.y;
  const auto length = dx * dx + dy * dy;
  const auto t = length == 0 ? 0 : std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length, 0.0, 1.0);
  return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
std::string elliptic_arc(std::string id = "g") {
  return "<EllipticArc2D><ID>" + id + "</ID>" + point("CenterPoint", 3, 4) + point("AxisX", 0, 1) +
      "<RadiusX>2</RadiusX><RadiusY>1</RadiusY><StartAngle>0</StartAngle>"
      "<EndAngle>1.5707963267948966</EndAngle></EllipticArc2D>";
}
void standard_curves() {
  const auto arc = convert(source(elliptic_arc()));
  require(diagnosed(arc, "SYMBOL_CURVE_APPROXIMATED"), "曲线近似必须声明误差");
  const auto vertices = points(arc);
  require(std::hypot(vertices.front().x - 3, vertices.front().y - 6) < 1e-9 &&
          std::hypot(vertices.back().x - 2, vertices.back().y - 4) < 1e-9, "旋转椭圆弧端点错误");
  for (unsigned i = 0; i <= 1000; ++i) {
    const auto angle = pi * static_cast<double>(i) / 2000;
    const Point2D actual{3 - std::sin(angle), 4 + 2 * std::cos(angle)};
    double nearest = 1e100;
    for (std::size_t n = 1; n < vertices.size(); ++n)
      nearest = std::min(nearest, distance(actual, vertices[n - 1], vertices[n]));
    require(nearest <= 0.001, "输出舍入后的椭圆弧误差超过合同");
  }
  const auto limited = convert(source(elliptic_arc()), 1);
  require(!limited.ok && limited.artifacts.empty() && diagnosed(limited, "RESOURCE_LIMIT_EXCEEDED"),
          "几何预算不足必须与源非法分开报告");
  const auto nested = points(convert(source(elliptic_arc("a") +
      "<LineSegment2D><ID>l</ID>" + point("StartPoint", 4, 6) + point("EndPoint", 3, 6) + "</LineSegment2D>"
      "<Polycurve2D><ID>g</ID><Curve>l</Curve><Curve>a</Curve></Polycurve2D>")));
  require(nested.front().x == 4 && nested.back().x == 2, "组合曲线不能丢失端点或子曲线");
}
void ngons_and_degenerate_rectangles() {
  const auto ngon = "<NGON><ID>g</ID>" + point("CenterPoint", 0, 0) +
      "<Radius>2</Radius><Sides>4</Sides><Rotation>0</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>";
  const auto vertices = points(convert(source(ngon)));
  require(vertices.size() == 5 && vertices[0].x == 2 && vertices[1].y == 2 &&
          vertices.front().x == vertices.back().x && vertices.front().y == vertices.back().y,
          "内接正多边形必须保持顶点、边数和闭合");
  auto outer = ngon;
  outer.replace(outer.find("true"), 4, "false");
  require(std::abs(points(convert(source(outer)))[0].x - 2 * std::sqrt(2.0)) < 0.0001,
          "外切正多边形半径必须按正文公式调整");
  const auto rectangle = "<Rectangle><ID>g</ID>" + point("Position", 1, 2) +
      "<Width>0</Width><Height>1</Height><Rotation>0</Rotation></Rectangle>";
  const auto line = points(convert(source(rectangle)));
  require(line.size() == 2 && line[0].x == 1 && line[0].y == 2 && line[1].x == 1 && line[1].y == 1,
          "单轴退化矩形必须精确投影为线段");
  auto dot = rectangle;
  dot.replace(dot.find("<Height>1"), 9, "<Height>0");
  const auto unsupported = convert(source(dot));
  require(!unsupported.ok && diagnosed(unsupported, "TARGET_SEMANTICS_UNCONFIRMED"),
          "点图元缺少目标合同不能伪造成功");
}
void visibility_and_properties() {
  const auto hidden = convert(source("<Circle2D><ID>g</ID>" + point("CenterPoint", 0, 0) + "<Radius>1</Radius></Circle2D>",
      "<LineColor>FF0000FF</LineColor><LineVisible>false</LineVisible><FillVisible>false</FillVisible>"));
  require(hidden.ok && !diagnosed(hidden, "SYMBOL_LINE_VISIBILITY_CONFLICT") &&
          hidden.artifacts[0].content.find("(circle") == std::string::npos,
          "明确隐藏的图形不能因线色不透明而重新显示");
  const std::string attribute = "<SymbolAttribute><ID>ref</ID><Key>Reference</Key><Value>U</Value>"
      "<ValueVisible>false</ValueVisible></SymbolAttribute>";
  const std::string symbol = "<Symbol><ID>s</ID><Name>parts</Name>"
      "<SubPart><Name>A</Name><Shapes>ref</Shapes></SubPart>"
      "<SubPart><Name>B</Name><Shapes>ref</Shapes></SubPart></Symbol>";
  const auto common = convert(root(attribute + symbol));
  require(common.ok && diagnosed(common, "SUBPART_REFERENCE_NATIVE") &&
          !diagnosed(common, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "隐藏Reference也应报告原生首值选择");
  auto visible = attribute;
  visible.replace(visible.find("false"), 5, "true");
  const auto static_text = convert(root(visible + symbol));
  require(static_text.ok && diagnosed(static_text, "SUBPART_REFERENCE_NATIVE") &&
          !diagnosed(static_text, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "原生Reference不再报告静态属性告警");
  require(std::count_if(static_text.diagnostics.begin(), static_text.diagnostics.end(), [](const auto& d) {
            return d.code == "SUBPART_REFERENCE_NATIVE" && d.message.find("首个源") != std::string::npos &&
                d.message.find("仅保存在源信息属性中") != std::string::npos && d.message.find("自动编号待验") != std::string::npos;
          }) == 1, "每个符号仅报告一次原生Reference选择及未验证的显示行为");
}
}  // namespace
int main() {
  try {
    standard_curves();
    ngons_and_degenerate_rectangles();
    visibility_and_properties();
    std::cout << "符号保真回归通过\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
