#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
namespace {
void finite(Point2D point) {
  const double magnitude = std::max(std::abs(point.x), std::abs(point.y));
  if (!std::isfinite(magnitude) || magnitude * (64 * std::numeric_limits<double>::epsilon()) > 0.00002)
    throw std::runtime_error("几何坐标超出有限数值/精度范围");
}
// 留出四位小数舍入与浮点预算；禁止用固定段数承诺固定误差。
constexpr double chord_budget = 0.0009;
double distance_to_segment(Point2D p, Point2D a, Point2D b) {
  const auto dx = b.x - a.x, dy = b.y - a.y;
  const auto length = dx * dx + dy * dy;
  const auto t = length == 0 ? 0 : std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length, 0.0, 1.0);
  return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
}  // namespace
Point2D rotate_translate(Point2D local, Point2D origin, double radians) {
  if (!std::isfinite(radians)) throw std::runtime_error("旋转角度必须有限");
  Point2D out{origin.x + local.x * std::cos(radians) - local.y * std::sin(radians),
              origin.y + local.x * std::sin(radians) + local.y * std::cos(radians)};
  finite(out);
  return out;
}
std::array<Point2D, 4> rectangle_corners(Point2D origin, double width, double height, double radians) {
  if (!std::isfinite(width) || !std::isfinite(height) || width <= 0 || height <= 0)
    throw std::runtime_error("矩形尺寸必须为有限正数");
  return {rotate_translate({0, 0}, origin, radians), rotate_translate({width, 0}, origin, radians),
          rotate_translate({width, -height}, origin, radians), rotate_translate({0, -height}, origin, radians)};
}
Point2D circle_point(Point2D center, double radius, double angle) {
  if (!std::isfinite(radius) || radius <= 0) throw std::runtime_error("半径必须为有限正数");
  return rotate_translate({radius, 0}, center, angle);
}
std::vector<Point2D> sample_arc(Point2D center, double radius, double begin, double end) {
  finite(center);
  (void)circle_point(center, radius, begin);
  const double sweep = end - begin;
  if (!std::isfinite(sweep) || sweep == 0 || std::abs(sweep) > 2 * 3.14159265358979323846 + 1e-12)
    throw std::runtime_error("圆弧角范围非法或退化");
  const double needed = std::ceil(std::abs(sweep) * std::sqrt(radius / (8 * chord_budget)));
  if (!std::isfinite(needed) || needed > kGeometryMaxSegments)
    throw std::runtime_error("曲线超过 4096 段精度预算");
  const auto count = std::max<std::size_t>(2, static_cast<std::size_t>(needed));
  std::vector<Point2D> out;
  for (std::size_t i = 0; i <= count; ++i)
    out.push_back(circle_point(center, radius, begin + sweep * static_cast<double>(i) / static_cast<double>(count)));
  return out;
}
std::vector<Point2D> sample_bezier(std::span<const Point2D> controls) {
  if (controls.size() < 2 || controls.size() > 64) throw std::runtime_error("贝塞尔控制点数须在 2..64 范围内");
  for (const auto p : controls) finite(p);
  std::vector<std::vector<Point2D>> pending{{controls.begin(), controls.end()}};
  std::vector<Point2D> out{controls.front()};
  while (!pending.empty()) {
    auto curve = std::move(pending.back()); pending.pop_back();
    double deviation = 0;
    for (const auto p : curve) deviation = std::max(deviation, distance_to_segment(p, curve.front(), curve.back()));
    if (deviation <= chord_budget) { out.push_back(curve.back()); }
    else {
      std::vector<Point2D> left{curve.front()}, right{curve.back()};
      for (std::size_t size = curve.size(); size > 1; --size) {
        for (std::size_t i = 0; i + 1 < size; ++i)
          curve[i] = {(curve[i].x + curve[i + 1].x) / 2, (curve[i].y + curve[i + 1].y) / 2};
        left.push_back(curve.front()); right.push_back(curve[size - 2]);
      }
      std::reverse(right.begin(), right.end());
      pending.push_back(std::move(right)); pending.push_back(std::move(left));
    }
    if (out.size() + pending.size() > kGeometryMaxSegments + 1)
      throw std::runtime_error("贝塞尔曲线超过 4096 段精度预算");
  }
  return out;
}
void append_connected(std::vector<Point2D>& result, std::span<const Point2D> segment) {
  if (segment.size() < 2) throw std::runtime_error("曲线缺少端点");
  for (const auto p : segment) finite(p);
  if (!result.empty() && std::hypot(result.back().x - segment.front().x, result.back().y - segment.front().y) > 1e-9)
    throw std::runtime_error("Polycurve2D 的有序曲线端点不连续");
  const auto skip = result.empty() ? 0 : 1;
  if (result.size() + segment.size() - skip > kGeometryMaxSegments + 1)
    throw std::runtime_error("组合曲线超过 4096 段上限");
  result.insert(result.end(), segment.begin() + skip, segment.end());
}
}  // namespace disa_converter::detail
