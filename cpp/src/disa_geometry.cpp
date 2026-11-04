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
// 留出目标量化与浮点预算；禁止用固定段数承诺固定误差。
constexpr double chord_budget = 0.0009;
void spend_work(std::size_t& remaining, std::size_t amount) {
  if (amount > remaining) throw GeometryResourceLimit("曲线计算超过 8M 步工作量预算");
  remaining -= amount;
}
double distance_to_segment(Point2D p, Point2D a, Point2D b) {
  const auto dx = b.x - a.x, dy = b.y - a.y;
  const auto length = dx * dx + dy * dy;
  const auto t = length == 0 ? 0 : std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length, 0.0, 1.0);
  return std::hypot(p.x - a.x - t * dx, p.y - a.y - t * dy);
}
}  // namespace
double computed_endpoint_error_bound(double scale) {
  return std::min(1e-7, 64 * std::numeric_limits<double>::epsilon() * std::max(1.0, scale));
}
bool within_computed_endpoint_error(Point2D point, Point2D anchor, double scale) {
  if (!std::isfinite(scale)) return false;
  const auto displacement = std::hypot(anchor.x - point.x, anchor.y - point.y);
  const auto total = chord_budget + displacement + std::sqrt(2.0) * 0.5 / kSExprDecimalScale + 0.00002;
  return displacement <= computed_endpoint_error_bound(scale) && total <= kGeometryTolerance;
}
ArcAngles normalize_arc_angles(double begin, double end, double max_radius, Point2D center) {
  constexpr double tau = 6.28318530717958647692;
  const auto sweep = end - begin;
  if (!std::isfinite(begin) || !std::isfinite(end) || !std::isfinite(sweep) || sweep == 0 ||
      std::abs(sweep) > tau + 1e-12 || !std::isfinite(max_radius) || max_radius <= 0)
    throw std::runtime_error("圆弧须为有限正半径、非零有向扫角且不超过一周");
  // TwoSum恢复源端角差的余项，防止减法已将真实开口舍入成一整周。
  const auto recovered_begin = sweep - end;
  const auto residual = (end - (sweep - recovered_begin)) + (-begin - recovered_begin);
  const bool full_circle = std::abs(sweep) == tau && residual == 0;
  if (!full_circle && std::abs(std::abs(sweep) - tau) <= 1e-12)
    throw GeometryPrecisionLimit("源端角不能严格证明整周，目标精度无法保证近整周开口");
  const auto magnitude = std::max(std::abs(center.x), std::abs(center.y)) +
      max_radius * std::max({1.0, std::abs(begin), std::abs(end)});
  if (!std::isfinite(center.x) || !std::isfinite(center.y) || !std::isfinite(magnitude) ||
      magnitude * (64 * std::numeric_limits<double>::epsilon()) > 0.00002)
    throw GeometryPrecisionLimit("圆弧角度与坐标的浮点误差超出目标精度预算");
  if (begin >= -tau && begin <= tau && end >= -tau && end <= tau) return {begin, sweep, full_circle};
  // 两端只平移同一个整数周；分别取模或给终角补周会改变有向轨迹。
  auto start = std::remainder(begin, tau);
  if (start + sweep > tau) start -= tau;
  else if (start + sweep < -tau) start += tau;
  return {start, sweep, full_circle};
}
void validate_geometry_segments(std::size_t max_segments) {
  if (max_segments == 0 || max_segments > kMaxCurveSegments)
    throw GeometryResourceLimit("曲线段数预算必须在 1..1048576 范围内");
}
void validate_target_polyline(ArrayView<Point2D> points) {
  if (points.size() < 2) throw GeometryPrecisionLimit("目标图形缺少可表达的非零边");
  const auto same = [](Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; };
  const auto rounded = [](Point2D point) {
    return Point2D{quantize_s_expr_decimal(point.x), quantize_s_expr_decimal(point.y)};
  };
  bool has_edge = false;
  for (std::size_t i = 1; i < points.size(); ++i) {
    finite(points[i - 1]);
    finite(points[i]);
    if (same(points[i - 1], points[i])) continue;
    has_edge = true;
    if (same(rounded(points[i - 1]), rounded(points[i])))
      throw GeometryPrecisionLimit("六位小数舍入会吞掉相邻非零边，需更高精度目标表达");
  }
  if (!has_edge) throw GeometryPrecisionLimit("曲线退化为点，目标线图元不能保留拓扑");
  if (!same(points.front(), points.back()) && same(rounded(points.front()), rounded(points.back())))
    throw GeometryPrecisionLimit("六位小数舍入会把开放曲线的首尾错误闭合");
}
void validate_target_circle(double radius) {
  if (!std::isfinite(radius) || radius <= 0) throw std::runtime_error("圆半径必须为有限正数");
  if (quantize_s_expr_decimal(radius) == 0)
    throw GeometryPrecisionLimit("圆半径经六位小数舍入为零，不能保留圆的拓扑");
}
bool snap_computed_ring_endpoints(std::vector<Point2D>& points, double scale, bool computed_start) {
  if (points.size() < 2 || !std::isfinite(scale)) return false;
  finite(points.front());
  finite(points.back());
  if (!within_computed_endpoint_error(points.front(), points.back(), scale)) return false;
  const auto same = [](Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; };
  const auto moved = computed_start ? points.front() : points.back();
  const auto anchor = computed_start ? points.back() : points.front();
  const auto neighbor = computed_start ? points[1] : points[points.size() - 2];
  if (!same(moved, neighbor) && same(anchor, neighbor)) return false;
  // 调用方须证明闭合语义及计算来源；吸附不能压塌原非零邻边。
  if (computed_start) points.front() = points.back();
  else points.back() = points.front();
  return true;
}
Point2D rotate_translate(Point2D local, Point2D origin, double radians) {
  if (!std::isfinite(radians)) throw std::runtime_error("旋转角度必须有限");
  Point2D out{origin.x + local.x * std::cos(radians) - local.y * std::sin(radians),
              origin.y + local.x * std::sin(radians) + local.y * std::cos(radians)};
  finite(out);
  return out;
}
std::array<Point2D, 4> rectangle_corners(Point2D origin, double width, double height, double radians) {
  if (!std::isfinite(width) || !std::isfinite(height) || width < 0 || height < 0)
    throw std::runtime_error("矩形尺寸必须为有限非负数");
  return {rotate_translate({0, 0}, origin, radians), rotate_translate({width, 0}, origin, radians),
          rotate_translate({width, -height}, origin, radians), rotate_translate({0, -height}, origin, radians)};
}
Point2D circle_point(Point2D center, double radius, double angle) {
  if (!std::isfinite(radius) || radius <= 0) throw std::runtime_error("半径必须为有限正数");
  return rotate_translate({radius, 0}, center, angle);
}
std::vector<Point2D> sample_arc(Point2D center, double radius, double begin, double end,
                              std::size_t max_segments, double chord_error) {
  validate_geometry_segments(max_segments);
  if (!std::isfinite(chord_error) || chord_error <= 0 || chord_error > chord_budget)
    throw std::logic_error("圆弧采样误差预算非法");
  finite(center);
  const auto angles = normalize_arc_angles(begin, end, radius, center);
  begin = angles.start;
  const auto sweep = angles.sweep;
  const bool full_circle = angles.full_circle;
  const std::size_t minimum = full_circle ? 4 : 2;
  const double needed = std::ceil(std::abs(sweep) * std::sqrt(radius / (8 * chord_error)));
  if (!std::isfinite(needed) || std::max(static_cast<double>(minimum), needed) > static_cast<double>(max_segments))
    throw GeometryResourceLimit("圆弧超过请求的曲线段数预算，无法满足 0.001 mm 精度");
  const auto count = std::max(minimum, static_cast<std::size_t>(needed));
  std::vector<Point2D> out;
  out.reserve(count + 1U);
  for (std::size_t i = 0; i <= count; ++i)
    out.push_back(circle_point(center, radius, begin + sweep * static_cast<double>(i) / static_cast<double>(count)));
  const auto scale = std::max({1.0, std::abs(center.x), std::abs(center.y),
      radius * std::max({1.0, std::abs(begin), std::abs(begin + sweep)})});
  if (full_circle && !snap_computed_ring_endpoints(out, scale))
    throw GeometryPrecisionLimit("整圆计算端点差异超出闭环吸附误差界");
  if (!full_circle && out.front().x == out.back().x && out.front().y == out.back().y)
    throw GeometryPrecisionLimit("开放圆弧计算端点发生碰撞，不能将源开口当作闭环");
  return out;
}
std::vector<Point2D> sample_bezier(ArrayView<Point2D> controls, std::size_t max_segments,
                                  std::size_t* shared_work, double chord_error) {
  validate_geometry_segments(max_segments);
  if (!std::isfinite(chord_error) || chord_error <= 0 || chord_error > chord_budget)
    throw std::logic_error("Bezier采样误差预算非法");
  if (controls.size() < 2) throw std::runtime_error("贝塞尔曲线至少需要两个控制点");
  std::size_t local_work = kGeometryMaxWork;
  auto& remaining_work = shared_work ? *shared_work : local_work;
  spend_work(remaining_work, controls.size());
  for (const auto p : controls) finite(p);
  struct Piece { std::vector<Point2D> controls; unsigned minimum_splits = 0; };
  spend_work(remaining_work, controls.size());
  const bool closed = controls.front().x == controls.back().x && controls.front().y == controls.back().y &&
      std::any_of(controls.begin(), controls.end(), [&](Point2D point) {
        return point.x != controls.front().x || point.y != controls.front().y;
      });
  // 闭合非点曲线至少细分两层，避免小闭环仅剩往返同一条弦。
  std::vector<Piece> pending{{{controls.begin(), controls.end()}, closed ? 2U : 0U}};
  std::vector<Point2D> out{controls.front()};
  while (!pending.empty()) {
    auto piece = std::move(pending.back()); pending.pop_back();
    auto curve = std::move(piece.controls);
    spend_work(remaining_work, curve.size());
    double deviation = 0;
    for (const auto p : curve) deviation = std::max(deviation, distance_to_segment(p, curve.front(), curve.back()));
    const auto dx = curve.back().x - curve.front().x, dy = curve.back().y - curve.front().y;
    const auto chord_squared = dx * dx + dy * dy;
    bool monotone = chord_squared > 0;
    bool all_same = true;
    double previous_projection = 0;
    spend_work(remaining_work, curve.size());
    for (const auto point : curve) {
      const auto projection = (point.x - curve.front().x) * dx + (point.y - curve.front().y) * dy;
      if (projection < previous_projection || projection < 0 || projection > chord_squared) monotone = false;
      previous_projection = projection;
      if (point.x != curve.front().x || point.y != curve.front().y) all_same = false;
    }
    // 仅靠弦距会吞掉小闭环或共线折返；沿弦控制点单调才可安全终止细分。
    if (piece.minimum_splits == 0 && deviation <= chord_error && (monotone || all_same)) { out.push_back(curve.back()); }
    else {
      // de Casteljau 分割为二次工作量；先核算再分配，不能用控制点个数冒充格式限制。
      if (curve.size() > (2U * remaining_work) / (curve.size() - 1U))
        throw GeometryResourceLimit("贝塞尔分割超过 8M 步工作量预算");
      spend_work(remaining_work, curve.size() * (curve.size() - 1U) / 2U);
      std::vector<Point2D> left{curve.front()}, right{curve.back()};
      left.reserve(curve.size()); right.reserve(curve.size());
      for (std::size_t size = curve.size(); size > 1; --size) {
        for (std::size_t i = 0; i + 1 < size; ++i)
          curve[i] = {(curve[i].x + curve[i + 1].x) / 2, (curve[i].y + curve[i + 1].y) / 2};
        left.push_back(curve.front()); right.push_back(curve[size - 2]);
      }
      std::reverse(right.begin(), right.end());
      const auto minimum_splits = piece.minimum_splits == 0 ? 0 : piece.minimum_splits - 1;
      pending.push_back({std::move(right), minimum_splits}); pending.push_back({std::move(left), minimum_splits});
    }
    if (out.size() + pending.size() > max_segments + 1U)
      throw GeometryResourceLimit("贝塞尔曲线超过请求的曲线段数预算");
  }
  return out;
}
void append_connected(std::vector<Point2D>& result, ArrayView<Point2D> segment,
                      std::size_t max_segments, bool source_zero_line,
                      std::optional<double> previous_computed_scale,
                      std::optional<double> next_computed_scale,
                      std::optional<Point2D> previous_anchor,
                      std::optional<Point2D> next_anchor) {
  validate_geometry_segments(max_segments);
  if (segment.empty() || (!source_zero_line && segment.size() < 2)) throw std::runtime_error("曲线缺少端点");
  for (const auto p : segment) finite(p);
  const auto same = [](Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; };
  if (source_zero_line) {
    if (segment.size() > 2 || segment.front().x != segment.back().x || segment.front().y != segment.back().y)
      throw std::runtime_error("源零长Line标记不能用于非零曲线");
    next_computed_scale = std::nullopt;
  }
  if (!result.empty()) {
    if (previous_anchor && next_anchor && !same(*previous_anchor, *next_anchor)) {
      if (source_zero_line)
        throw GeometryPrecisionLimit("源零长Line与前端点的可证源锚不一致，不能省略源点");
      throw std::runtime_error("Polycurve2D 的可证源接点不一致");
    }
    const auto anchor = previous_anchor ? *previous_anchor : next_anchor ? *next_anchor :
        next_computed_scale ? result.back() : segment.front();
    const auto eligible = [&](Point2D point, std::optional<double> scale) {
      return same(point, anchor) || (scale && within_computed_endpoint_error(point, anchor, *scale));
    };
    if (!eligible(result.back(), previous_computed_scale) || !eligible(segment.front(), next_computed_scale)) {
      if (previous_computed_scale || next_computed_scale || source_zero_line)
        throw GeometryPrecisionLimit("曲线接缝缺少匹配的计算来源或超出各端机器误差界");
      throw std::runtime_error("Polycurve2D 的精确有序曲线端点不连续");
    }
    if (segment.size() > 1 && !same(segment.front(), segment[1]) && same(anchor, segment[1]))
      throw GeometryPrecisionLimit("接缝规范化会压塌真实非零后边");
    if (result.size() > 1 && !same(result.back(), result[result.size() - 2]) &&
        same(anchor, result[result.size() - 2]))
      throw GeometryPrecisionLimit("接缝规范化会压塌真实非零前边");
    result.back() = anchor;
  }
  if (source_zero_line) {
    if (result.empty()) result.push_back(segment.front());
    return;
  }
  const auto skip = result.empty() ? 0 : 1;
  if (result.size() + segment.size() - skip > max_segments + 1U)
    throw GeometryResourceLimit("组合曲线超过请求的曲线段数预算");
  result.insert(result.end(), segment.begin() + skip, segment.end());
}
}  // namespace disa_converter::detail
