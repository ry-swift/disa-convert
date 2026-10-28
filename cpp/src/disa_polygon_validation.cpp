#include "disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
namespace {
bool same(Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; }
long double cross(Point2D a, Point2D b, Point2D c) {
  return (static_cast<long double>(b.x) - a.x) * (static_cast<long double>(c.y) - a.y) -
         (static_cast<long double>(b.y) - a.y) * (static_cast<long double>(c.x) - a.x);
}
int side(Point2D a, Point2D b, Point2D p) {
  const auto dx = static_cast<long double>(b.x) - a.x;
  const auto dy = static_cast<long double>(b.y) - a.y;
  const auto px = static_cast<long double>(p.x) - a.x;
  const auto py = static_cast<long double>(p.y) - a.y;
  const auto value = dx * py - dy * px;
  const auto error = 64 * std::numeric_limits<double>::epsilon() *
      (std::abs(dx * py) + std::abs(dy * px));
  return std::abs(value) <= error ? 0 : (value > 0 ? 1 : -1);
}
bool intersects(Point2D a, Point2D b, Point2D c, Point2D d) {
  if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
      std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y)) return false;
  // 数值误差范围内的近共线按可能接触处理，不能以不确定符号放行拓扑变化。
  return side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0;
}
int simple_orientation(std::span<const Point2D> points, std::size_t& work) {
  const auto count = points.size() - 1;
  long double area = 0, magnitude = 0;
  for (std::size_t i = 0; i < count; ++i) {
    if (same(points[i], points[i + 1])) throw std::runtime_error("面轮廓包含零长边");
    const auto next = (i + 2) % count;
    const auto a = points[i], b = points[i + 1], c = points[next];
    if (side(a, b, c) == 0 &&
        (static_cast<long double>(b.x) - a.x) * (static_cast<long double>(c.x) - b.x) +
        (static_cast<long double>(b.y) - a.y) * (static_cast<long double>(c.y) - b.y) < 0)
      throw std::runtime_error("面轮廓相邻边发生重叠或回折");
    const auto term = cross(points.front(), points[i], points[i + 1]);
    area += term;
    magnitude += std::abs(term);
    for (std::size_t j = i + 2; j < count; ++j) {
      if (i == 0 && j + 1 == count) continue;
      if (work == 0) throw GeometryResourceLimit("面轮廓拓扑检查超过 8M 边对预算");
      --work;
      if (intersects(points[i], points[i + 1], points[j], points[j + 1]))
        throw std::runtime_error("面轮廓存在自交、非相邻接触或无法排除的近共线接触");
    }
  }
  if (std::abs(area) <= 64 * std::numeric_limits<double>::epsilon() * magnitude)
    throw std::runtime_error("面轮廓面积为零或低于可靠数值精度");
  return area > 0 ? 1 : -1;
}
}  // namespace

void validate_simple_polygon(std::span<const Point2D> points) {
  if (points.size() < 4 || !same(points.front(), points.back()))
    throw std::runtime_error("面轮廓必须闭合且至少有三条边");
  validate_target_polyline(points);
  std::size_t work = kGeometryMaxWork;
  const auto orientation = simple_orientation(points, work);
  std::vector<Point2D> rounded;
  rounded.reserve(points.size());
  for (const auto point : points)
    rounded.push_back({quantize_s_expr_decimal(point.x), quantize_s_expr_decimal(point.y)});
  try {
    if (simple_orientation(rounded, work) != orientation)
      throw GeometryPrecisionLimit("六位小数舍入改变面轮廓绕向");
  } catch (const GeometryResourceLimit&) { throw; }
    catch (const std::runtime_error& e) {
    throw GeometryPrecisionLimit(std::string("六位小数舍入不能保留面轮廓拓扑: ") + e.what());
  }
}
}  // namespace disa_converter::detail
