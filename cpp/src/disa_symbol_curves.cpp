#include "disa_symbol_geometry.hpp"
#include "disa_curve_closure.hpp"
#include "disa_geometry.hpp"
#include "disa_rectangle_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
namespace {
constexpr double pi = 3.14159265358979323846;

std::vector<Point2D> elliptic_arc_points(const DisaSymbolEllipticArcRecord& arc,
                                        std::size_t max_segments, double chord_error) {
  validate_geometry_segments(max_segments);
  if (!std::isfinite(arc.radius_x) || !std::isfinite(arc.radius_y) ||
      arc.radius_x <= 0 || arc.radius_y <= 0)
    throw std::runtime_error("椭圆弧的半径或角度范围非法");
  const auto angles = normalize_arc_angles(arc.start_angle, arc.end_angle,
                                          std::max(arc.radius_x, arc.radius_y), arc.center);
  const auto sweep = angles.sweep;
  const auto scale = std::max(std::abs(arc.axis_x.x), std::abs(arc.axis_x.y));
  if (!std::isfinite(scale) || scale == 0) throw std::runtime_error("椭圆弧的 AxisX 必须为非零有限方向");
  Point2D axis{arc.axis_x.x / scale, arc.axis_x.y / scale};
  const auto norm = std::hypot(axis.x, axis.y);
  axis.x /= norm;
  axis.y /= norm;
  // 二阶导数范数不超过最大半径；弦误差界保留目标量化预算。
  const auto required = std::ceil(std::abs(sweep) * std::sqrt(std::max(arc.radius_x, arc.radius_y) / (8 * chord_error)));
  const bool full_circle = angles.full_circle;
  const std::size_t minimum = full_circle ? 4 : 1;
  if (!std::isfinite(required) || std::max(static_cast<double>(minimum), required) > static_cast<double>(max_segments))
    throw GeometryResourceLimit("椭圆弧超过曲线分段预算");
  const auto segments = std::max(minimum, static_cast<std::size_t>(required));
  const auto rotation = std::atan2(axis.y, axis.x);
  std::vector<Point2D> points;
  points.reserve(segments + 1);
  for (std::size_t i = 0; i <= segments; ++i) {
    const auto angle = angles.start + sweep * static_cast<double>(i) / static_cast<double>(segments);
    points.push_back(rotate_translate({arc.radius_x * std::cos(angle), arc.radius_y * std::sin(angle)},
                                      arc.center, rotation));
  }
  if (full_circle) {
    const auto endpoint_scale = std::max({1.0, std::abs(arc.center.x), std::abs(arc.center.y),
        std::max(arc.radius_x, arc.radius_y) *
            std::max({1.0, std::abs(angles.start), std::abs(angles.start + sweep)})});
    if (!snap_computed_ring_endpoints(points, endpoint_scale))
      throw GeometryPrecisionLimit("整椭圆计算端点差异超出闭环吸附误差界");
    // 整椭圆不能因采样或量化退化成往返线；沿用有界拓扑检查而非仅检查非零边。
    try { validate_simple_polygon(points); }
    catch (const GeometryResourceLimit&) { throw; }
    catch (const GeometryPrecisionLimit&) { throw; }
    catch (const std::runtime_error& error) {
      throw GeometryPrecisionLimit(std::string("整椭圆采样不能保留闭环拓扑: ") + error.what());
    }
  }
  if (!full_circle && points.front().x == points.back().x && points.front().y == points.back().y)
    throw GeometryPrecisionLimit("开放椭圆弧计算端点发生碰撞，不能将源开口当作闭环");
  return points;
}
}  // namespace

std::optional<Point2D> point_curve_center(const std::string& reference, const DisaSymbolMaps& maps,
                                         std::size_t& work, std::size_t depth) {
  if (depth >= 128 || work == 0) throw GeometryResourceLimit("点笔画引用超过预算");
  --work;
  if (const auto line = maps.line_segments.find(reference); line != maps.line_segments.end()) {
    const auto a = line->second->start, b = line->second->end;
    if (a.x == b.x && a.y == b.y && std::isfinite(a.x) && std::isfinite(a.y)) return a;
    return std::nullopt;
  }
  const auto poly = maps.polycurves.find(reference);
  if (poly == maps.polycurves.end() || poly->second->curves.empty()) return std::nullopt;
  std::optional<Point2D> center;
  for (const auto& ref : poly->second->curves) {
    const auto point = point_curve_center(ref, maps, work, depth + 1);
    if (!point || (center && (center->x != point->x || center->y != point->y))) return std::nullopt;
    center = point;
  }
  return center;
}

CurveEndpoint curve_endpoint(const std::string& ref, const DisaSymbolMaps& maps,
                             std::size_t& work, bool first, std::size_t depth) {
  if (depth >= 128 || work == 0) throw GeometryResourceLimit("曲线端点来源超过引用工作量或深度预算");
  --work;
  if (const auto found = maps.arcs.find(ref); found != maps.arcs.end()) {
    const auto& arc = *found->second;
    return {std::max({1.0, std::abs(arc.center.x), std::abs(arc.center.y),
        arc.radius * std::max({1.0, std::abs(arc.start_angle), std::abs(arc.end_angle)})}),
        false, curve_source_anchor(ref, maps, first, work, depth)};
  }
  if (const auto found = maps.elliptic_arcs.find(ref); found != maps.elliptic_arcs.end()) {
    const auto& arc = *found->second;
    return {std::max({1.0, std::abs(arc.center.x), std::abs(arc.center.y),
        std::max(arc.radius_x, arc.radius_y) *
            std::max({1.0, std::abs(arc.start_angle), std::abs(arc.end_angle)})}), false, {}};
  }
  if (const auto line = maps.line_segments.find(ref); line != maps.line_segments.end())
    return {{}, line->second->start.x == line->second->end.x &&
                                line->second->start.y == line->second->end.y,
            first ? line->second->start : line->second->end};
  if (const auto bezier = maps.beziers.find(ref); bezier != maps.beziers.end()) {
    if (!bezier->second->points.empty())
      return {{}, false, first ? bezier->second->points.front() : bezier->second->points.back()};
    return {};
  }
  const auto polycurve = maps.polycurves.find(ref);
  if (polycurve != maps.polycurves.end() && !polycurve->second->curves.empty()) {
    const auto& curves = polycurve->second->curves;
    std::optional<Point2D> trailing_anchor;
    for (std::size_t i = 0; i < curves.size(); ++i) {
      const auto endpoint = curve_endpoint(curves[first ? i : curves.size() - 1 - i], maps, work, first, depth + 1);
      // 零长Line接点已锚定实际采样末点，不能再把它当作可移动的计算端。
      if (first) return endpoint;
      if (!endpoint.source_zero_line) return trailing_anchor ? CurveEndpoint{{}, false, trailing_anchor} : endpoint;
      if (!trailing_anchor) trailing_anchor = endpoint.anchor;
    }
    return {{}, true, trailing_anchor};
  }
  return {};
}

bool is_linear_symbol_curve(const std::string& reference, const DisaSymbolMaps& maps,
                            std::size_t& remaining_work, std::size_t depth) {
  if (depth >= 128 || remaining_work == 0) throw GeometryResourceLimit("面轮廓超过引用工作量或深度预算");
  --remaining_work;
  if (maps.line_segments.find(reference) != maps.line_segments.end()) return true;
  if (const auto rectangle = maps.rectangles.find(reference); rectangle != maps.rectangles.end())
    return !rectangle_has_chamfer(*rectangle->second) ||
        std::none_of(rectangle->second->corners.begin(), rectangle->second->corners.end(),
                     [](auto corner) { return corner == DisaRectangleCorner::Elliptic; });
  const auto found = maps.polycurves.find(reference);
  if (found == maps.polycurves.end()) return false;
  return std::all_of(found->second->curves.begin(), found->second->curves.end(), [&](const auto& child) {
    return is_linear_symbol_curve(child, maps, remaining_work, depth + 1);
  });
}

std::vector<Point2D> ngon_points(const DisaSymbolNgonRecord& ngon, std::size_t max_segments) {
  validate_geometry_segments(max_segments);
  if (!std::isfinite(ngon.sides) || ngon.sides < 3 || ngon.sides > 100 ||
      std::floor(ngon.sides) != ngon.sides || !std::isfinite(ngon.radius) || ngon.radius <= 0 ||
      !std::isfinite(ngon.rotation) || std::abs(ngon.rotation) > 2 * pi)
    throw std::runtime_error("正多边形的边数、半径或旋转角度非法");
  const auto count = static_cast<std::size_t>(ngon.sides);
  if (count > max_segments) throw GeometryResourceLimit("正多边形超过曲线分段预算");
  // 规范正文的 IsCircumscribed=true 表示顶点在给定圆上，false 使用外切半径。
  const auto radius = ngon.inscribed ? ngon.radius : ngon.radius / std::cos(pi / ngon.sides);
  std::vector<Point2D> points;
  points.reserve(count + 1);
  for (std::size_t i = 0; i < count; ++i)
    points.push_back(circle_point(ngon.center, radius, ngon.rotation + 2 * pi * static_cast<double>(i) / ngon.sides));
  points.push_back(points.front());
  try { validate_simple_polygon(points); }
  catch (const GeometryResourceLimit&) { throw; }
  catch (const GeometryPrecisionLimit&) { throw; }
  catch (const std::runtime_error& error) {
    throw GeometryPrecisionLimit(std::string("正多边形计算不能保留二维闭环拓扑: ") + error.what());
  }
  return points;
}

std::vector<Point2D> sample_symbol_curve(const std::string& reference, const DisaSymbolMaps& maps,
                                        std::size_t max_segments, std::size_t depth, std::size_t* shared_work,
                                        bool* closed_seams_normalized, double chord_error) {
  validate_geometry_segments(max_segments);
  if (!std::isfinite(chord_error) || chord_error <= 0 || chord_error > 0.0009)
    throw std::logic_error("曲线采样误差预算非法");
  std::size_t local_work = kGeometryMaxWork;
  auto& remaining_work = shared_work ? *shared_work : local_work;
  if (remaining_work == 0) throw GeometryResourceLimit("组合曲线超过共享计算工作量预算");
  --remaining_work;
  if (depth >= 128) throw GeometryResourceLimit("组合曲线超过引用深度预算");
  if (const auto rectangle = maps.rectangles.find(reference); rectangle != maps.rectangles.end())
    return rectangle_outline(*rectangle->second, max_segments, &remaining_work);
  if (const auto line = maps.line_segments.find(reference); line != maps.line_segments.end())
    return {line->second->start, line->second->end};
  if (const auto arc = maps.arcs.find(reference); arc != maps.arcs.end())
    return sample_arc(arc->second->center, arc->second->radius, arc->second->start_angle,
                       arc->second->end_angle, max_segments, chord_error);
  if (const auto arc = maps.elliptic_arcs.find(reference); arc != maps.elliptic_arcs.end())
    return elliptic_arc_points(*arc->second, max_segments, chord_error);
  if (const auto bezier = maps.beziers.find(reference); bezier != maps.beziers.end())
    return sample_bezier(bezier->second->points, max_segments, &remaining_work, chord_error);
  if (const auto polycurve = maps.polycurves.find(reference); polycurve != maps.polycurves.end()) {
    std::vector<Point2D> points;
    CurveEndpoint previous;
    for (const auto& child : polycurve->second->curves) {
      const auto used = points.empty() ? 0 : points.size() - 1;
      const auto line = maps.line_segments.find(child);
      const bool zero_line = line != maps.line_segments.end() &&
          line->second->start.x == line->second->end.x && line->second->start.y == line->second->end.y;
      const auto segment = sample_symbol_curve(child, maps, std::max<std::size_t>(1, max_segments - used),
                                               depth + 1, &remaining_work, closed_seams_normalized, chord_error);
      // 单点递归结果只可能来自已核对的源零长Line链，不能按距离删除真实短边。
      const bool no_op = zero_line || segment.size() == 1;
      const auto start = curve_endpoint(child, maps, remaining_work, true, depth + 1);
      append_curve_segment(points, segment, max_segments, no_op, previous, start, closed_seams_normalized);
      previous = no_op ? CurveEndpoint{{}, false, start.anchor} :
          curve_endpoint(child, maps, remaining_work, false, depth + 1);
    }
    if (points.empty()) throw std::runtime_error("组合曲线不能为空");
    if (depth == 0 && points.size() == 1)
      throw GeometryPrecisionLimit("组合曲线退化为点，目标线图元不能保留拓扑");
    return points;
  }
  throw std::runtime_error("组合曲线缺少支持的 Curve2D 引用: " + reference);
}
}  // namespace disa_converter::detail
