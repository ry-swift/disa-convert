#include "disa_symbol_ellipse.hpp"
#include "disa_symbol_common.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {

std::optional<SymbolGraphic> ellipse_graphic(const DisaSymbolEllipseRecord& ellipse,
                                           std::vector<DisaDiagnostic>* diagnostics, const std::string& path,
                                           std::size_t max_segments) {
  validate_geometry_segments(max_segments);
  auto fail = [&](std::string code, std::string message) -> std::optional<SymbolGraphic> {
    if (diagnostics) diagnostics->push_back(disa_blocking(std::move(code), std::move(message), path));
    return std::nullopt;
  };
  const auto finite_point = [](Point2D point) { return std::isfinite(point.x) && std::isfinite(point.y); };
  if (!finite_point(ellipse.center) || !finite_point(ellipse.axis_x) ||
      !std::isfinite(ellipse.radius_x) || !std::isfinite(ellipse.radius_y) ||
      ellipse.radius_x <= 0.0 || ellipse.radius_y <= 0.0) {
    return fail("INVALID_SYMBOL_ELLIPSE", "Ellipse center and axis must be finite; radii must be finite and positive.");
  }
  // 先缩放再归一化，避免合法的大方向向量在求长度时溢出。
  const double scale = std::max(std::abs(ellipse.axis_x.x), std::abs(ellipse.axis_x.y));
  if (scale == 0.0) return fail("INVALID_SYMBOL_ELLIPSE", "Ellipse AxisX must be nonzero.");
  Point2D axis{ellipse.axis_x.x / scale, ellipse.axis_x.y / scale};
  const double length = std::hypot(axis.x, axis.y);
  axis.x /= length;
  axis.y /= length;
  const double radius = std::max(ellipse.radius_x, ellipse.radius_y);
  // 给浮点运算预留 0.00002 mm；异常大坐标不能以无法兑现的精度静默输出。
  const double magnitude = std::max(std::abs(ellipse.center.x), std::abs(ellipse.center.y)) + radius;
  if (!std::isfinite(magnitude) || magnitude * (64.0 * std::numeric_limits<double>::epsilon()) > 0.00002) {
    return fail("SYMBOL_ELLIPSE_PRECISION_LIMIT", "Ellipse coordinates exceed the 0.001 mm precision budget.");
  }
  SymbolGraphic graphic;
  if (std::abs(ellipse.radius_x - ellipse.radius_y) <= 1e-9) {
    graphic.kind = "circle";
    graphic.center = ellipse.center;
    graphic.radius = ellipse.radius_x;
    return graphic;
  }
  // 参数曲线二阶导数范数 <= R，弦插值误差 <= R * (2*pi/N)^2 / 8。
  // 0.0009 mm 几何误差 + 六位小数舍入 sqrt(2)*0.0000005 + 浮点预算 < 0.001 mm。
  const double required = kDisaPi * std::sqrt(radius / (2.0 * 0.0009));
  if (!std::isfinite(required) || required > static_cast<double>(max_segments)) {
    return fail("RESOURCE_LIMIT_EXCEEDED", "椭圆超过请求的曲线段数预算，无法满足 0.001 mm 精度。");
  }
  const auto segments = std::max<std::size_t>(12U, static_cast<std::size_t>(std::ceil(required / 4.0)) * 4U);
  if (segments > max_segments)
    return fail("RESOURCE_LIMIT_EXCEEDED", "椭圆闭合采样超过请求的曲线段数预算。");
  graphic.kind = "polyline";
  graphic.points.reserve(segments + 1U);
  for (std::size_t index = 0; index < segments; ++index) {
    const double angle = 2.0 * kDisaPi * static_cast<double>(index) / static_cast<double>(segments);
    const double x = ellipse.radius_x * std::cos(angle);
    const double y = ellipse.radius_y * std::sin(angle);
    const Point2D point{ellipse.center.x + axis.x * x - axis.y * y,
                        ellipse.center.y + axis.y * x + axis.x * y};
    if (!finite_point(point)) return fail("INVALID_SYMBOL_ELLIPSE", "Ellipse coordinate calculation overflowed.");
    graphic.points.push_back(point);
  }
  graphic.points.push_back(graphic.points.front());
  // 椭圆天然是简单二维环，首尾相同仍不足以排除计算或量化后塌成往返线。
  try { validate_simple_polygon(graphic.points); }
  catch (const GeometryResourceLimit& e) { return fail("RESOURCE_LIMIT_EXCEEDED", e.what()); }
  catch (const std::runtime_error& e) {
    return fail("TARGET_PRECISION_LIMIT", std::string("椭圆计算或量化不能保留二维轮廓: ") + e.what());
  }
  if (diagnostics) diagnostics->push_back({"warning", "SYMBOL_ELLIPSE_APPROXIMATED",
      "Ellipse converted to a closed polyline with contour error <= 0.001 mm.", path});
  return graphic;
}

}  // namespace disa_converter::detail
