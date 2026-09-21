#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
constexpr double pi = 3.14159265358979323846;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string decimal(double value) {
  std::ostringstream out;
  out << std::setprecision(17) << value;
  return out.str();
}

std::string point_xml(std::string name, Point2D value) {
  return "<" + name + "><X>" + decimal(value.x) + "</X><Y>" + decimal(value.y) + "</Y></" + name + ">";
}

std::string source_xml(double rx, double ry, Point2D center = {3.937, -2.286},
                       std::string axis = {}, bool fallback = false, std::string style = {}) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
         "<Ellipse2D><ID>e</ID>" + point_xml("CenterPoint", center) + axis +
         "<RadiusX>" + decimal(rx) + "</RadiusX><RadiusY>" + decimal(ry) + "</RadiusY></Ellipse2D>"
         "<SymbolShape><ID>sh</ID><Shape>e</Shape>" + style + "</SymbolShape>"
         "<Symbol><ID>s</ID><Name>ellipse</Name>" +
         (fallback ? "" : "<SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart>") + "</Symbol></root>";
}

CliResult convert(const std::string& source) {
  return run_conversion({.input_name = "ellipse.dsym", .input_format = "disa-xml-dsym",
                         .output_format = "auto", .source_bytes = source.size()}, source);
}

const SExprNode* find(const SExprNode& node, std::string_view head) {
  if (!node.is_list()) return nullptr;
  if (!node.items.empty() && node.items.front().value == head) return &node;
  for (const auto& child : node.items) {
    if (const auto* found = find(child, head)) return found;
  }
  return nullptr;
}

void diagnostic(const CliResult& result, std::string_view code, std::string_view severity) {
  require(std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& item) {
    return item.code == code && item.severity == severity;
  }) == 1, "Expected exactly one diagnostic: " + std::string(code));
}

std::vector<Point2D> output_points(const CliResult& result) {
  require(result.ok && result.exit_code == 0 && result.artifacts.size() == 1U, "Ellipse conversion failed");
  diagnostic(result, "SYMBOL_ELLIPSE_APPROXIMATED", "warning");
  const auto document = parse_s_expr_document(result.artifacts.front().content);
  const auto* polyline = find(document.expressions.front(), "polyline");
  require(polyline != nullptr, "Expected polyline");
  const auto* pts = find(*polyline, "pts");
  require(pts != nullptr, "Missing output points");
  std::vector<Point2D> points;
  for (std::size_t index = 1; index < pts->items.size(); ++index) {
    const auto& xy = pts->items[index];
    require(xy.items.size() == 3U && xy.items.front().value == "xy", "Invalid xy node");
    points.push_back({std::stod(xy.items[1].value), std::stod(xy.items[2].value)});
  }
  require(points.size() >= 13U && points.size() <= 4097U && (points.size() - 1U) % 4U == 0U,
          "Segment count outside contract");
  require(points.front().x == points.back().x && points.front().y == points.back().y, "Polyline must close exactly");
  return points;
}

void check_contour(double rx, double ry, Point2D axis, bool omit_axis = false, bool fallback = false,
                   Point2D center = {3.937, -2.286}) {
  const auto result = convert(source_xml(rx, ry, center, omit_axis ? "" : point_xml("AxisX", axis), fallback));
  const auto points = output_points(result);
  const double angle0 = std::atan2(axis.y, axis.x);
  const auto exact = [&](double angle) {
    return Point2D{center.x + rx * std::cos(angle) * std::cos(angle0) - ry * std::sin(angle) * std::sin(angle0),
                   center.y + rx * std::cos(angle) * std::sin(angle0) + ry * std::sin(angle) * std::cos(angle0)};
  };
  const auto segments = points.size() - 1U;
  // 独立检查输出文本重读后的每条边，而非只检查生成函数或图元名称。
  for (std::size_t index = 0; index < segments; ++index) {
    for (int sample = 0; sample <= 16; ++sample) {
      const double fraction = static_cast<double>(sample) / 16.0;
      const auto target = exact(2.0 * pi * (static_cast<double>(index) + fraction) / static_cast<double>(segments));
      const auto& start = points[index];
      const auto& end = points[index + 1U];
      const Point2D actual{start.x + fraction * (end.x - start.x), start.y + fraction * (end.y - start.y)};
      require(std::hypot(actual.x - target.x, actual.y - target.y) <= 0.001,
              "Serialized contour exceeds 0.001 mm");
    }
  }
  const auto major_start = exact(0.0);
  require(std::hypot(points.front().x - major_start.x, points.front().y - major_start.y) < 0.000072,
          "Axis orientation or coordinate rounding changed");
  require(std::hypot((points[0].x + points[segments / 2U].x) / 2.0 - center.x,
                     (points[0].y + points[segments / 2U].y) / 2.0 - center.y) < 0.000072,
          "Ellipse center changed");
}

void circle_and_style() {
  const auto circle = convert(source_xml(3.0, 3.0, {}, point_xml("AxisX", {3.0, 4.0})));
  require(circle.ok && circle.diagnostics.empty(), "Equal radii must convert without approximation warning");
  const auto document = parse_s_expr_document(circle.artifacts.front().content);
  require(find(document.expressions.front(), "circle") && !find(document.expressions.front(), "polyline"),
          "Equal radii must remain a circle");
  for (const bool visible : {false, true}) {
    const auto style = "<LineWidth>0.254</LineWidth><LineStyle>Dash</LineStyle><LineVisible>" +
                       std::string(visible ? "true" : "false") + "</LineVisible><FillStyle>Solid</FillStyle>";
    const auto result = convert(source_xml(0.889, 1.016, {}, {}, false, style));
    if (!visible) {
      require(result.ok, "历史隐藏轮廓必须恢复兼容");
      diagnostic(result, "DISA_LEGACY_COMPATIBILITY", "warning");
    }
    (void)output_points(result);
    const auto styled = parse_s_expr_document(result.artifacts.front().content);
    const auto* graphic = find(styled.expressions.front(), "polyline");
    const auto* stroke = find(*graphic, "stroke");
    const auto* fill = find(*graphic, "fill");
    require(stroke && fill, "Ellipse lost style");
    require(find(*stroke, "width")->items[1].value == (visible ? "0.254" : "0"), "Line visibility or width changed");
    require(find(*stroke, "type")->items[1].value == "dash", "Line style changed");
    require(find(*fill, "type")->items[1].value == "outline", "Solid fill changed");
  }
}

void blocked(const std::string& source, std::string_view code) {
  const auto result = convert(source);
  if (code == "SYMBOL_ELLIPSE_PRECISION_LIMIT" || code == "SYMBOL_ELLIPSE_SEGMENT_LIMIT") {
    require(result.ok && result.artifacts.front().content.find("(native_view absent)") != std::string::npos,
            "超出旧离散预算的合法椭圆必须保留完整模型");
    diagnostic(result, "DISA_NATIVE_VIEW_UNAVAILABLE", "warning");
    return;
  }
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty(), "Invalid ellipse must block all artifacts");
  diagnostic(result, code, "blocking");
}

void invalid_parameters() {
  for (const bool fallback : {false, true}) {
    blocked(source_xml(0, 1, {}, {}, fallback), "INVALID_SYMBOL_ELLIPSE");
    blocked(source_xml(1, -1, {}, {}, fallback), "INVALID_SYMBOL_ELLIPSE");
    blocked(source_xml(1, 2, {}, point_xml("AxisX", {0, 0}), fallback), "INVALID_SYMBOL_ELLIPSE");
    blocked(source_xml(1, 2, {}, "<AxisX><X>bad</X><Y>1</Y></AxisX>", fallback), "INVALID_DISA_NUMBER");
    blocked(source_xml(1, 2, {}, "<AxisX><X>1e309</X><Y>0</Y></AxisX>", fallback), "INVALID_DISA_NUMBER");
    blocked(source_xml(1e308, 1e308, {1e308, 0}, {}, fallback), "SYMBOL_ELLIPSE_PRECISION_LIMIT");
    blocked(source_xml(1, 2, {1e15, 0}, {}, fallback), "SYMBOL_ELLIPSE_PRECISION_LIMIT");
    blocked(source_xml(4000, 1, {}, {}, fallback), "SYMBOL_ELLIPSE_SEGMENT_LIMIT");
  }
  for (const std::string invalid : {"nan", "inf", "1e309", "bad"}) {
    auto source = source_xml(3, 4);
    const auto position = source.find("<RadiusX>3</RadiusX>");
    source.replace(position, std::string("<RadiusX>3</RadiusX>").size(), "<RadiusX>" + invalid + "</RadiusX>");
    blocked(source, "INVALID_DISA_NUMBER");
  }
}

void batch_contract() {
  ConversionRequest request;
  request.input_name = "batch";
  request.input_format = "disa-xml-dsym";
  request.batch_files = {{"good.dsym", source_xml(0.889, 1.016)}, {"circle.dsym", source_xml(1, 1)}};
  const auto good = run_conversion(request, {});
  require(good.ok && good.artifacts.size() == 1U, "Batch with approximation must succeed");
  diagnostic(good, "SYMBOL_ELLIPSE_APPROXIMATED", "warning");
  request.batch_files[1].source = source_xml(0, 1);
  const auto bad = run_conversion(request, {});
  require(!bad.ok && bad.artifacts.empty(), "Invalid sibling must prevent partial batch output");
}
}  // namespace

int main() {
  try {
    check_contour(0.889, 1.016, {1, 0}, true);
    check_contour(0.889, 1.016, {1, 0}, true, true);
    check_contour(3, 4, {3, 4});
    check_contour(3, 4, {0, -2});
    check_contour(0.00001, 20, {-7, 3});
    check_contour(0.00003, 0.00001, {1, 0});
    check_contour(3000, 1, {1, 0});
    check_contour(1, 2, {1e308, 1e308});
    check_contour(1, 2, {1e-300, 1e-300});
    check_contour(1, 2, {3, 4}, false, false, {1e8, -1e8});
    const double boundary = 0.0018 * (4096.0 / pi) * (4096.0 / pi);
    require(output_points(convert(source_xml(boundary * (1.0 - 1e-12), 1))).size() == 4097U,
            "4096-segment boundary must succeed");
    blocked(source_xml(boundary * (1.0 + 1e-12), 1), "SYMBOL_ELLIPSE_SEGMENT_LIMIT");
    circle_and_style();
    invalid_parameters();
    batch_contract();
    std::cout << "ellipse geometry, serialization, styles and guards passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
