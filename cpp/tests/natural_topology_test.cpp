#include "disa_converter/converter.hpp"
#include "disa_converter/symbol.hpp"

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

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

std::string decimal(double value) {
  std::ostringstream out;
  out << std::setprecision(17) << value;
  return out.str();
}

std::string point(std::string name, double x, double y) {
  return "<" + name + "><X>" + decimal(x) + "</X><Y>" + decimal(y) + "</Y></" + name + ">";
}

std::string ellipse(double rx, double ry, double center = 0) {
  return "<Ellipse2D><ID>g</ID>" + point("CenterPoint", center, center) + point("AxisX", 1, 0) +
      "<RadiusX>" + decimal(rx) + "</RadiusX><RadiusY>" + decimal(ry) + "</RadiusY></Ellipse2D>";
}

std::string rectangle(double width, double height, double center = 0, double rotation = 0) {
  return "<Rectangle><ID>g</ID>" + point("Position", center, center) +
      "<Width>" + decimal(width) + "</Width><Height>" + decimal(height) + "</Height>"
      "<Rotation>" + decimal(rotation) + "</Rotation></Rectangle>";
}

std::string arc(bool elliptic, double center, double end, bool wrapped = false) {
  const std::string type = elliptic ? "EllipticArc2D" : "Arc2D";
  const auto curve = "<" + type + "><ID>" + (wrapped ? "a" : "g") + "</ID>" +
      point("CenterPoint", center, center) +
      (elliptic ? point("AxisX", 1, 0) + "<RadiusX>1</RadiusX><RadiusY>0.5</RadiusY>" : "<Radius>1</Radius>") +
      "<StartAngle>0</StartAngle><EndAngle>" + decimal(end) + "</EndAngle></" + type + ">";
  return curve + (wrapped ? "<Polycurve2D><ID>g</ID><Curve>a</Curve></Polycurve2D>" : "");
}

CliResult convert(const std::string& geometry, bool drawing = false, bool footprint = false) {
  const auto owner = footprint ?
      "<FootprintLine><ID>sh</ID><Shape>g</Shape><Layer>DocumentLayer</Layer><LineWidth>0.1</LineWidth>"
      "</FootprintLine><Footprint><ID>f</ID><Name>natural</Name><Purpose>Component</Purpose>"
      "<Shapes>sh</Shapes></Footprint>" :
      "<SymbolShape><ID>sh</ID><Shape>g</Shape></SymbolShape><Symbol><ID>s</ID><Name>natural</Name>" +
      std::string(drawing ? "<Purpose>Drawing</Purpose>" : "<Purpose>Component</Purpose>") +
      "<SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>";
  const auto xml = "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" +
      geometry + owner + "</root>";
  ConversionRequest request{};
  request.input_name = footprint ? "natural.dfoo" : "natural.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  request.source_bytes = xml.size();
  return run_conversion(request, xml);
}

void precision_rejected(const std::string& geometry, bool drawing = false, bool footprint = false) {
  const auto result = convert(geometry, drawing, footprint);
  require(!result.ok && result.artifacts.empty() && std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
      [](const auto& d) { return d.severity == "blocking" && d.code == "TARGET_PRECISION_LIMIT"; }),
      "源自然图形因计算或量化损失拓扑时须精度拒绝，不能发布产物");
}

void natural_loops_keep_two_dimensions() {
  for (const bool drawing : {false, true}) {
    precision_rejected(ellipse(1, 1e-7), drawing);
    precision_rejected(ellipse(1e-11, 1, 1e6), drawing);
    precision_rejected(rectangle(1e-11, 1, 1e6), drawing);
    precision_rejected(rectangle(1, 1e-11, 1e6), drawing);
    precision_rejected(rectangle(1e-7, 1), drawing);
    require(convert(ellipse(3, 4), drawing).ok, "普通椭圆不得回退");
    require(convert(rectangle(2, 1, 100, 0.3), drawing).ok, "旋转正宽高矩形不得回退");
    require(convert(rectangle(0, 1), drawing).ok && convert(rectangle(1, 0), drawing).ok,
        "源声明零宽或零高矩形须保持既有线表达");
  }
  precision_rejected(ellipse(1, 1e-7), false, true);
  precision_rejected(rectangle(1e-11, 1, 1e6), false, true);
  const auto ngon = [](double radius) {
    return "<NGON><ID>g</ID>" + point("CenterPoint", 0, 0) + "<Radius>" + decimal(radius) +
        "</Radius><Sides>5</Sides><Rotation>0.2</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>";
  };
  precision_rejected(ngon(1e-7));
  require(convert(ngon(1)).ok, "普通正多边形不得回退");
}

void open_arcs_cannot_collide_into_loops() {
  for (const bool drawing : {false, true}) for (const bool elliptic : {false, true}) {
    for (const bool wrapped : {false, true}) {
      precision_rejected(arc(elliptic, 1e6, 2 * pi - 1e-11, wrapped), drawing);
      precision_rejected(arc(elliptic, 1e6, 2 * pi - 1e-10, wrapped), drawing);
      if (!elliptic) {
        precision_rejected(arc(false, 0, 4e-6, wrapped), drawing);
        precision_rejected(arc(false, 1e6, 4e-6, wrapped), drawing);
      }
      require(convert(arc(elliptic, 0, 2 * pi, wrapped), drawing).ok, "严格整周闭环不得回退");
    }
  }
  const auto native = convert(arc(false, 0, pi / 2));
  require(native.ok && native.artifacts.front().content.find("(arc") != std::string::npos &&
      native.artifacts.front().content.find("(polyline") == std::string::npos, "普通单圆弧须保留原生arc");
}

void general_strokes_may_cross_themselves() {
  const Point2D vertices[]{{0, 0}, {2, 2}, {0, 2}, {2, 0}, {0, 0}};
  std::string geometry, references;
  for (std::size_t i = 0; i < 4; ++i) {
    const auto id = "l" + std::to_string(i);
    geometry += "<LineSegment2D><ID>" + id + "</ID>" + point("StartPoint", vertices[i].x, vertices[i].y) +
        point("EndPoint", vertices[i + 1].x, vertices[i + 1].y) + "</LineSegment2D>";
    references += "<Curve>" + id + "</Curve>";
  }
  geometry += "<Polycurve2D><ID>g</ID>" + references + "</Polycurve2D>";
  require(convert(geometry).ok && convert(geometry, true).ok && convert(geometry, false, true).ok,
      "一般笔画不能被天然简单环规则错误限制");
}
}  // namespace

int main() {
  try {
    natural_loops_keep_two_dimensions();
    open_arcs_cannot_collide_into_loops();
    general_strokes_may_cross_themselves();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
