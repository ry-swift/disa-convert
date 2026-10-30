#include "disa_converter/converter.hpp"
#include "../src/disa_geometry.hpp"
#include "../src/disa_symbol_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;
constexpr double pi = 3.14159265358979323846;
constexpr double tau = 2 * pi;
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
template <typename Function>
void precision_failure(Function function) {
  try { function(); }
  catch (const GeometryPrecisionLimit&) { return; }
  throw std::runtime_error("无法严格证明闭环的近整周必须精度拒绝，不能吸附开口");
}
std::string decimal(double value) {
  std::ostringstream stream;
  stream << std::setprecision(17) << value;
  return stream.str();
}
std::string source(double start, double end, bool elliptic, bool footprint) {
  const std::string type = elliptic ? "EllipticArc2D" : "Arc2D";
  const std::string geometry = "<" + type + "><ID>a</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>" +
      (elliptic ? "<AxisX><X>1</X><Y>0</Y></AxisX><RadiusX>2</RadiusX><RadiusY>1</RadiusY>" :
                  "<Radius>1</Radius>") +
      "<StartAngle>" + decimal(start) + "</StartAngle><EndAngle>" + decimal(end) + "</EndAngle></" + type + ">";
  const std::string owner = footprint ?
      "<FootprintLine><ID>drawing</ID><Shape>a</Shape><Layer>DocumentLayer</Layer><LineWidth>0.1</LineWidth>"
      "</FootprintLine><Footprint><ID>f</ID><Name>closure</Name><Shapes>drawing</Shapes></Footprint>" :
      "<SymbolShape><ID>drawing</ID><Shape>a</Shape></SymbolShape><Symbol><ID>s</ID><Name>closure</Name>"
      "<SubPart><Name>1</Name><Shapes>drawing</Shapes></SubPart></Symbol>";
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + geometry + owner + "</root>";
}
CliResult convert(double start, double end, bool elliptic, bool footprint) {
  const auto xml = source(start, end, elliptic, footprint);
  ConversionRequest request{};
  request.input_name = footprint ? "closure.dfoo" : "closure.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  request.source_bytes = xml.size();
  return run_conversion(request, xml);
}
std::vector<Point2D> ellipse(double start, double end) {
  DisaSymbolEllipticArcRecord arc{"a", {}, 2, 1, {1, 0}, start, end};
  DisaSymbolMaps maps;
  maps.elliptic_arcs.emplace(arc.id, &arc);
  return sample_symbol_curve(arc.id, maps, 4096);
}
void exact_full_turns_and_translations_remain_supported() {
  for (const auto [start, end] : {std::pair{0.0, tau}, {0.0, -tau}, {-pi, pi}, {pi, -pi},
                                {tau, 2 * tau}, {-tau, -2 * tau}, {0.5, 0.5 + tau}, {0.5, 0.5 - tau}}) {
    require(normalize_arc_angles(start, end, 2).full_circle, "严格整周及共同平移必须保留闭环身份");
    for (const auto& points : {sample_arc({}, 1, start, end), ellipse(start, end)}) {
      require(points.size() >= 5 && points.front().x == points.back().x && points.front().y == points.back().y,
              "正反向整圆与整椭圆必须严格闭合");
    }
    for (const bool elliptic : {false, true}) for (const bool footprint : {false, true}) {
      const auto result = convert(start, end, elliptic, footprint);
      require(result.ok && result.artifacts.size() == 1, "整周符号和封装的转换兼容性不得回退");
    }
  }
  const auto ordinary = sample_arc({}, 1, 0.5, 2.0);
  const auto translated = sample_arc({}, 1, 0.5 + tau, 2.0 + tau);
  require(ordinary.size() == translated.size(), "非整周历史整体平移须保持分段数");
  for (std::size_t i = 0; i < ordinary.size(); ++i)
    require(std::hypot(ordinary[i].x - translated[i].x, ordinary[i].y - translated[i].y) < 1e-12,
            "非整周历史整体平移须保持轨迹");
}
void near_turns_cannot_become_closed() {
  for (const double sign : {-1.0, 1.0}) {
    for (const auto angles : {std::pair{0.0, sign * (tau - 1e-14)},
          {0.0, sign * std::nextafter(tau, 0.0)}, {0.0, sign * (tau + 1e-14)},
          {sign * 1e-16, sign * tau}, {sign * tau, sign * (2 * tau - 1e-14)}}) {
      const auto start = angles.first, end = angles.second;
      precision_failure([&] { normalize_arc_angles(start, end, 2); });
      precision_failure([&] { sample_arc({}, 1, start, end); });
      precision_failure([&] { ellipse(start, end); });
      for (const bool elliptic : {false, true}) for (const bool footprint : {false, true}) {
        const auto result = convert(start, end, elliptic, footprint);
        require(!result.ok && result.exit_code == 1 && result.artifacts.empty() &&
            std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& diagnostic) {
              return diagnostic.severity == "blocking" && diagnostic.code == "TARGET_PRECISION_LIMIT";
            }), "近整周的生产转换必须明确拒绝，不能输出伪闭环产物");
      }
    }
  }
}
}  // namespace

int main() {
  try {
    exact_full_turns_and_translations_remain_supported();
    near_turns_cannot_become_closed();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
