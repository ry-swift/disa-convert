#include "disa_converter/converter.hpp"
#include "../src/disa_geometry.hpp"
#include "../src/disa_symbol_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;
constexpr double pi = 3.14159265358979323846;
constexpr double tau = 2 * pi;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
void near(Point2D actual, Point2D expected, double tolerance = 1e-12) {
  require(std::hypot(actual.x - expected.x, actual.y - expected.y) <= tolerance, "圆弧点或方向不符");
}
template <typename Error, typename F>
void rejects(F operation) {
  try { operation(); }
  catch (const Error&) { return; }
  throw std::runtime_error("非法、精度或预算边界未被拒绝");
}
std::string decimal(double value) {
  std::ostringstream out;
  out << std::setprecision(17) << value;
  return out.str();
}
std::string root(const std::string& body) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + body + "</root>";
}
std::string arc_xml(double start, double end, const std::string& radius = "2") {
  return "<Arc2D><ID>a</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>" + radius +
      "</Radius><StartAngle>" + decimal(start) + "</StartAngle><EndAngle>" + decimal(end) +
      "</EndAngle></Arc2D>";
}
std::string active_xml(const std::string& geometry, bool footprint, const std::string& shape = "a") {
  return root(geometry + (footprint ?
      "<FootprintLine><ID>sh</ID><Shape>" + shape + "</Shape><Layer>DocumentLayer</Layer>"
      "<LineWidth>0.1</LineWidth></FootprintLine><Footprint><ID>f</ID><Name>arc</Name>"
      "<Shapes>sh</Shapes></Footprint>" :
      "<SymbolShape><ID>sh</ID><Shape>" + shape + "</Shape></SymbolShape><Symbol><ID>s</ID>"
      "<Name>arc</Name><SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol>"));
}
CliResult convert(const std::string& source, bool footprint = false, std::size_t segments = 4096) {
  return run_conversion({.input_name = footprint ? "arc.dfoo" : "arc.dsym",
      .input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym", .max_curve_segments = segments}, source);
}
bool diagnosed(const CliResult& result, std::string_view code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& item) {
    return item.code == code && item.severity == "blocking";
  });
}

void signed_sweep_and_shared_period_preserve_trace() {
  const auto standard = normalize_arc_angles(-pi / 2, pi / 3, 2);
  require(standard.start == -pi / 2 && standard.sweep == pi / 3 + pi / 2,
          "标准角不应被重新归一化");
  const auto clockwise = sample_arc({3, 4}, 2, 3 * pi / 2, pi);
  near(clockwise.front(), {3, 2});
  near(clockwise.back(), {1, 4});
  require(std::all_of(clockwise.begin(), clockwise.end(), [](Point2D point) {
    return point.x <= 3 + 1e-12 && point.y <= 4 + 1e-12;
  }), "顺时针四分之一圆不得变为另一侧四分之三圆");
  const auto ordinary = sample_arc({}, 2, pi / 2, pi);
  const auto shifted = sample_arc({}, 2, 5 * pi / 2, 3 * pi);
  require(ordinary.size() == shifted.size(), "整周平移不能改变分段数");
  for (std::size_t i = 0; i < ordinary.size(); ++i) near(ordinary[i], shifted[i]);
  const auto raw_start = 3 * tau - 2.7, raw_end = 3 * tau - 6.7;
  const auto normalized = normalize_arc_angles(raw_start, raw_end, 1);
  require(normalized.start >= -tau && normalized.start <= tau &&
          normalized.start + normalized.sweep >= -tau &&
          std::abs(normalized.sweep + 4) < 1e-12,
          "越界负扫角须整体再平移一周且保留原始负四弧度跨度");
  const auto backward_shifted = sample_arc({}, 1, raw_start, raw_end);
  for (const auto index : {std::size_t{0}, backward_shifted.size() / 2, backward_shifted.size() - 1}) {
    const auto angle = raw_start + (raw_end - raw_start) * static_cast<double>(index) /
        static_cast<double>(backward_shifted.size() - 1);
    near(backward_shifted[index], {std::cos(angle), std::sin(angle)});
  }
  double traced_sweep = 0;
  for (std::size_t i = 1; i < backward_shifted.size(); ++i) {
    const auto a = backward_shifted[i - 1], b = backward_shifted[i];
    traced_sweep += std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);
  }
  require(std::abs(traced_sweep + 4) < 1e-12, "整体越界归一后不能改变顺时针方向或跨度");
  for (const auto sign : {-1.0, 1.0}) {
    const auto circle = sample_arc({}, 2, 0, sign * tau);
    near(circle.front(), circle.back(), 0);
    require(circle.size() >= 5 && std::hypot(circle[1].x - 2, circle[1].y) > 0,
            "正负整圆都须保留闭合非零轨迹");
  }
}

void native_gsym_uses_the_same_signed_arc() {
  DisaSymbolArcRecord arc{.id = "a", .center = {3, 4}, .radius = 2,
      .start_angle = 3 * pi / 2, .end_angle = pi};
  DisaSymbolMaps maps;
  maps.arcs.emplace("a", &arc);
  const DisaSymbolShapeRecord shape{.id = "sh", .shape = "a"};
  const auto graphic = graphic_from_symbol_shape(shape, maps, nullptr, {});
  require(graphic && graphic->kind == "arc", "非整圆应保留原生三点圆弧");
  near(*graphic->start, {3, 2});
  near(*graphic->mid, {3 - std::sqrt(2.0), 4 - std::sqrt(2.0)});
  near(*graphic->end, {1, 4});
  require(arc.start_angle == 3 * pi / 2 && arc.end_angle == pi, "原生投影不得改写源角记录");
  arc.start_angle = 0;
  arc.end_angle = -tau;
  require(graphic_from_symbol_shape(shape, maps, nullptr, {})->kind == "circle",
          "负整圆应使用与正整圆相同的原生圆");
}

void rotated_elliptic_arcs_and_nested_curves_keep_direction() {
  DisaSymbolEllipticArcRecord arc{.id = "a", .center = {3, 4}, .radius_x = 2, .radius_y = 1,
      .axis_x = {0, 1}, .start_angle = 0, .end_angle = -pi / 2};
  DisaSymbolLineSegmentRecord line{.id = "l", .start = {4, 4}, .end = {4, 3}};
  DisaSymbolPolycurveRecord inner{.id = "inner", .curves = {"a", "l"}};
  DisaSymbolPolycurveRecord outer{.id = "outer", .curves = {"inner"}};
  DisaSymbolMaps maps;
  maps.elliptic_arcs.emplace("a", &arc);
  maps.line_segments.emplace("l", &line);
  maps.polycurves.emplace("inner", &inner);
  maps.polycurves.emplace("outer", &outer);
  const auto points = sample_symbol_curve("a", maps, 4096);
  require(arc.start_angle == 0 && arc.end_angle == -pi / 2, "采样不得改写源椭圆弧角记录");
  near(points.front(), {3, 6});
  near(points.back(), {4, 4});
  require(std::all_of(points.begin(), points.end(), [](Point2D point) {
    return point.x >= 3 - 1e-12 && point.y >= 4 - 1e-12;
  }), "旋转椭圆弧不能反向或变为补弧");
  const auto nested = sample_symbol_curve("outer", maps, 4096);
  near(nested.front(), {3, 6});
  near(nested.back(), {4, 3});
  rejects<GeometryResourceLimit>([&] { sample_symbol_curve("outer", maps, 2); });
  arc.end_angle = -tau;
  const auto full = sample_symbol_curve("a", maps, 4096);
  near(full.front(), full.back(), 0);
}

void tiny_full_ellipses_keep_area_or_fail_precision() {
  for (const auto sign : {-1.0, 1.0}) {
    DisaSymbolEllipticArcRecord arc{.id = "a", .radius_x = 0.0002, .radius_y = 0.0001,
        .start_angle = 0, .end_angle = sign * tau};
    DisaSymbolMaps maps;
    maps.elliptic_arcs.emplace("a", &arc);
    const auto points = sample_symbol_curve("a", maps, 4);
    require(points.size() == 5, "可表达的微小整椭圆至少保留四条边");
    near(points.front(), points.back(), 0);
    rejects<GeometryResourceLimit>([&] { sample_symbol_curve("a", maps, 3); });
    arc.radius_x = 0.001;
    arc.radius_y = 0.000001;
    const auto fine = sample_symbol_curve("a", maps, 4);
    require(fine.size() == 5, "六位可表达的窄椭圆须保留闭环");
    near(fine[1], {0, sign * 0.000001});
    arc.radius_y = 0.0000001;
    rejects<GeometryPrecisionLimit>([&] { sample_symbol_curve("a", maps, 4096); });
    for (const bool footprint : {false, true}) {
      const auto ellipse = [&](const std::string& rx, const std::string& ry) {
        return "<EllipticArc2D><ID>a</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
            "<RadiusX>" + rx + "</RadiusX><RadiusY>" + ry + "</RadiusY><StartAngle>0</StartAngle>"
            "<EndAngle>" + decimal(sign * tau) + "</EndAngle></EllipticArc2D>";
      };
      const auto source = active_xml(ellipse("0.0002", "0.0001"), footprint);
      require(convert(source, footprint, 4).ok, "正负微小整椭圆须保留可表达的闭环");
      require(convert(active_xml(ellipse("0.001", "0.000001"), footprint), footprint, 4).ok,
              "六位可表达的窄椭圆不能沿用四位精度误拒绝");
      const auto limited = convert(source, footprint, 3);
      require(!limited.ok && limited.artifacts.empty() && diagnosed(limited, "RESOURCE_LIMIT_EXCEEDED"),
              "少于四段预算须在生成整椭圆前拒绝");
      for (const auto radii : {std::pair{"0.001", "0.0000001"}, std::pair{"0.000000001", "0.000000001"}}) {
        const auto collapsed = convert(active_xml(ellipse(radii.first, radii.second), footprint), footprint);
        require(!collapsed.ok && collapsed.artifacts.empty() && diagnosed(collapsed, "TARGET_PRECISION_LIMIT"),
                "整椭圆六位小数量化成线或点必须单列精度错误且无产物");
      }
    }
  }
}

void invalid_and_unreliable_angles_stay_blocking() {
  for (const auto angles : {std::pair{0.0, 0.0}, std::pair{0.0, tau + 0.1},
      std::pair{0.0, -tau - 0.1}, std::pair{0.0, std::numeric_limits<double>::infinity()},
      std::pair{std::numeric_limits<double>::quiet_NaN(), 1.0}})
    rejects<std::runtime_error>([&] { normalize_arc_angles(angles.first, angles.second, 2); });
  rejects<GeometryPrecisionLimit>([] { normalize_arc_angles(1e12, 1e12 + 0.25, 2); });
  rejects<GeometryPrecisionLimit>([] { normalize_arc_angles(0, 1, 2, {1e12, 0}); });
  rejects<GeometryResourceLimit>([] { sample_arc({}, 2, 0, -pi, 1); });
  for (const bool footprint : {false, true}) {
    for (const auto end : {0.0, tau + 0.1, -tau - 0.1}) {
      const auto result = convert(active_xml(arc_xml(0, end), footprint), footprint);
      require(!result.ok && result.artifacts.empty() && diagnosed(result, "INVALID_DISA_GEOMETRY"),
              "源非法角必须明确失败且无产物");
    }
    const auto imprecise = convert(active_xml(arc_xml(1e12, 1e12 + 0.25), footprint), footprint);
    require(!imprecise.ok && imprecise.artifacts.empty() && diagnosed(imprecise, "TARGET_PRECISION_LIMIT"),
            "极大角度应单列目标精度错误");
  }
}

void source_compatibility_warns_without_rewriting_or_skipping_orphans() {
  for (const bool footprint : {false, true}) {
    for (const auto angles : {std::pair{pi / 2, 0.0}, std::pair{5 * pi / 2, 3 * pi},
        std::pair{3 * tau - 2.7, 3 * tau - 6.7}}) {
      const auto result = convert(active_xml(arc_xml(angles.first, angles.second), footprint), footprint);
      require(result.ok && result.artifacts.size() == 1, "有向历史圆弧应转换成功");
      require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& item) {
        return item.severity == "warning" && item.code == "DISA_LEGACY_COMPATIBILITY" &&
            item.message.find("Arc2D[0]") != std::string::npos;
      }), "兼容告警必须携带源圆弧路径");
    }
    const auto orphan = arc_xml(pi / 2, 0) +
        "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>";
    const auto result = convert(active_xml(orphan, footprint, "c"), footprint);
    require(result.ok && std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& item) {
      return item.code == "DISA_LEGACY_COMPATIBILITY" && item.message.find("历史圆弧") != std::string::npos;
    }), "未引用圆弧也应执行同一源约束和兼容告警");
    const auto standard = convert(active_xml(arc_xml(0, pi / 2), footprint), footprint);
    require(standard.ok && std::none_of(standard.diagnostics.begin(), standard.diagnostics.end(), [](const auto& item) {
      return item.message.find("历史圆弧") != std::string::npos;
    }), "标准正扫角不得误报历史兼容");
  }
}
}  // namespace

int main() {
  try {
    signed_sweep_and_shared_period_preserve_trace();
    native_gsym_uses_the_same_signed_arc();
    rotated_elliptic_arcs_and_nested_curves_keep_direction();
    tiny_full_ellipses_keep_area_or_fail_precision();
    invalid_and_unreliable_angles_stay_blocking();
    source_compatibility_warns_without_rewriting_or_skipping_orphans();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
