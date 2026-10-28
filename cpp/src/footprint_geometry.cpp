#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_symbol_ellipse.hpp"
#include "disa_rectangle_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <sstream>

namespace disa_converter::detail {
namespace {

std::uint64_t fnv1a64(std::string_view value, std::uint64_t seed) {
  std::uint64_t hash = seed;
  for (const unsigned char byte : value) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::string stable_uuid(std::string_view seed) {
  const auto high = fnv1a64(seed, 1469598103934665603ULL);
  const auto low = fnv1a64(seed, 1099511628211ULL);
  std::ostringstream out;
  out << std::hex << std::setfill('0') << std::setw(8) << static_cast<std::uint32_t>(high >> 32U) << '-'
      << std::setw(4) << static_cast<std::uint16_t>(high >> 16U) << '-' << std::setw(4)
      << static_cast<std::uint16_t>(high) << '-' << std::setw(4) << static_cast<std::uint16_t>(low >> 48U) << '-'
      << std::setw(12) << (low & 0x0000ffffffffffffULL);
  return out.str();
}

FootprintDiagnostic blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}

struct SourceEndpoint {
  std::optional<Point2D> anchor;
  const DisaSymbolArcRecord* arc = nullptr;
  const DisaSymbolEllipticArcRecord* elliptic_arc = nullptr;
  const std::string* closed_object = nullptr;
  double angle = 0;
};

std::optional<double> exact_sum(double a, double b) {
  const auto sum = a + b;
  const auto recovered_b = sum - a;
  const auto residual = (a - (sum - recovered_b)) + (b - recovered_b);
  // TwoSum的余项排除“代数坐标相等”本身已吞掉真实微间隙的情况。
  return std::isfinite(sum) && residual == 0 ? std::optional<double>{sum} : std::nullopt;
}

SourceEndpoint source_endpoint(const std::string& reference, const DisaSymbolMaps& maps,
    bool first, std::size_t& work, std::size_t depth = 0) {
  if (work == 0 || depth >= 128) throw GeometryResourceLimit("闭环来源检查超过引用工作量或深度预算");
  --work;
  if (const auto found = maps.line_segments.find(reference); found != maps.line_segments.end())
    return {.anchor = first ? found->second->start : found->second->end};
  if (const auto found = maps.beziers.find(reference); found != maps.beziers.end()) {
    const auto& points = found->second->points;
    return points.empty() ? SourceEndpoint{} : SourceEndpoint{.anchor = first ? points.front() : points.back()};
  }
  if (const auto found = maps.arcs.find(reference); found != maps.arcs.end()) {
    const auto& arc = *found->second;
    const auto angle = first ? arc.start_angle : arc.end_angle;
    SourceEndpoint result{.arc = &arc, .angle = angle};
    constexpr double half_pi = 1.57079632679489661923;
    const auto quarter = std::round(angle / half_pi);
    // 仅接受源角度严格等于已知四分之一周；不得把邻近角度或端点推断为闭合。
    if (quarter >= -4 && quarter <= 4 && angle == quarter * half_pi) {
      const Point2D direction[]{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
      const auto unit = direction[(static_cast<int>(quarter) + 4) % 4];
      const auto x = exact_sum(arc.center.x, arc.radius * unit.x);
      const auto y = exact_sum(arc.center.y, arc.radius * unit.y);
      if (x && y) result.anchor = Point2D{*x, *y};
    }
    return result;
  }
  if (const auto found = maps.elliptic_arcs.find(reference); found != maps.elliptic_arcs.end())
    return {.elliptic_arc = found->second,
        .angle = first ? found->second->start_angle : found->second->end_angle};
  if (const auto found = maps.circles.find(reference); found != maps.circles.end())
    return {.closed_object = &found->second->id};
  if (const auto found = maps.ellipses.find(reference); found != maps.ellipses.end())
    return {.closed_object = &found->second->id};
  if (const auto found = maps.rectangles.find(reference); found != maps.rectangles.end())
    return {.closed_object = &found->second->id};
  if (const auto found = maps.ngons.find(reference); found != maps.ngons.end())
    return {.closed_object = &found->second->id};
  if (const auto found = maps.polycurves.find(reference); found != maps.polycurves.end()) {
    const auto& children = found->second->curves;
    if (!children.empty())
      // 源末尾零长Line仍是精确闭环锚点，尽管采样不会为它增加目标线段。
      return source_endpoint(first ? children.front() : children.back(), maps, first, work, depth + 1);
  }
  return {};
}

bool same_source_endpoint(const SourceEndpoint& first, const SourceEndpoint& last) {
  if (first.anchor && last.anchor && first.anchor->x == last.anchor->x && first.anchor->y == last.anchor->y)
    return true;
  if (first.closed_object && first.closed_object == last.closed_object) return true;
  const bool same_circle = first.arc && last.arc && first.arc->center.x == last.arc->center.x &&
      first.arc->center.y == last.arc->center.y && first.arc->radius == last.arc->radius;
  const auto* a = first.elliptic_arc;
  const auto* b = last.elliptic_arc;
  const bool same_ellipse = a && b && a->center.x == b->center.x && a->center.y == b->center.y &&
      a->radius_x == b->radius_x && a->radius_y == b->radius_y &&
      a->axis_x.x == b->axis_x.x && a->axis_x.y == b->axis_x.y;
  if (!same_circle && !same_ellipse) return false;
  constexpr double tau = 6.28318530717958647692;
  const auto first_plus_turn = exact_sum(first.angle, tau);
  const auto last_plus_turn = exact_sum(last.angle, tau);
  return first.angle == last.angle || (last_plus_turn && first.angle == *last_plus_turn) ||
      (first_plus_turn && last.angle == *first_plus_turn);
}

void snap_proven_curve_loop(std::vector<Point2D>& points, const std::string& reference,
    const DisaSymbolMaps& maps, std::size_t& work, std::size_t depth) {
  if (points.size() < 2) return;
  const bool computed_closed = points.front().x == points.back().x && points.front().y == points.back().y;
  const auto first = source_endpoint(reference, maps, true, work, depth);
  const auto last = source_endpoint(reference, maps, false, work, depth);
  if (!same_source_endpoint(first, last)) {
    // 双精度三角运算也可能吞掉微隙；采样值恰好相等不能替代源闭环身份。
    if (computed_closed && (first.arc || last.arc || first.elliptic_arc || last.elliptic_arc))
      throw GeometryPrecisionLimit("计算端点发生碰撞，无法证明源曲线具有闭环身份");
    return;
  }
  if (computed_closed) return;
  // 先证明源端点身份，再按机器误差界移动计算端；精确Line/Bezier锚点保持不变。
  if (const auto scale = curve_endpoint(reference, maps, work, false, depth).computed_scale)
    snap_computed_ring_endpoints(points, *scale);
  else if (const auto scale = curve_endpoint(reference, maps, work, true, depth).computed_scale)
    snap_computed_ring_endpoints(points, *scale, true);
}

std::vector<Point2D> footprint_curve_points(const std::string& reference, const DisaSymbolMaps& maps,
    std::size_t max_segments, std::vector<FootprintDiagnostic>& diagnostics, const std::string& path,
    bool& approximated, std::size_t& remaining_work, std::size_t depth = 0) {
  validate_geometry_segments(max_segments);
  if (remaining_work == 0) throw GeometryResourceLimit("封装组合曲线超过共享计算工作量预算");
  --remaining_work;
  if (depth >= 128) throw GeometryResourceLimit("封装组合曲线超过引用深度预算");
  if (const auto rectangle = maps.rectangles.find(reference); rectangle != maps.rectangles.end()) {
    const auto& r = *rectangle->second;
    if (rectangle_has_chamfer(r) &&
        std::find(r.corners.begin(), r.corners.end(), DisaRectangleCorner::Elliptic) != r.corners.end())
      approximated = true;
    return rectangle_outline(r, max_segments, &remaining_work);
  }
  if (const auto ngon = maps.ngons.find(reference); ngon != maps.ngons.end())
    return ngon_points(*ngon->second, max_segments);
  if (const auto polycurve = maps.polycurves.find(reference); polycurve != maps.polycurves.end()) {
    std::vector<Point2D> points;
    std::optional<double> previous_computed_scale;
    for (const auto& child : polycurve->second->curves) {
      const auto used = points.empty() ? 0 : points.size() - 1;
      const auto line = maps.line_segments.find(child);
      const bool zero_line = line != maps.line_segments.end() &&
          line->second->start.x == line->second->end.x && line->second->start.y == line->second->end.y;
      const auto segment = footprint_curve_points(child, maps, std::max<std::size_t>(1, max_segments - used),
          diagnostics, path, approximated, remaining_work, depth + 1);
      const bool no_op = zero_line || segment.size() == 1;
      append_connected(points, segment, max_segments, no_op, previous_computed_scale);
      if (!no_op) previous_computed_scale = curve_endpoint(child, maps, remaining_work, false, depth + 1).computed_scale;
    }
    if (points.empty()) throw std::runtime_error("封装组合曲线不能为空");
    if (depth == 0 && points.size() == 1)
      throw GeometryPrecisionLimit("封装组合曲线退化为点，目标线图元不能保留拓扑");
    snap_proven_curve_loop(points, reference, maps, remaining_work, depth);
    return points;
  }
  if (const auto ellipse = maps.ellipses.find(reference); ellipse != maps.ellipses.end()) {
    std::vector<DisaDiagnostic> errors;
    const auto graphic = ellipse_graphic(*ellipse->second, &errors, path, max_segments);
    for (const auto& error : errors)
      if (error.severity == "blocking") diagnostics.push_back({error.severity, error.code, error.message, error.path});
    if (!graphic) return {};
    approximated = true;
    if (graphic->kind == "circle")
      return sample_arc(*graphic->center, *graphic->radius, 0, 2 * 3.14159265358979323846, max_segments);
    return graphic->points;
  }
  if (const auto circle = maps.circles.find(reference); circle != maps.circles.end()) {
    approximated = true;
    return sample_arc(circle->second->center, circle->second->radius, 0, 2 * 3.14159265358979323846, max_segments);
  }
  if (!maps.line_segments.contains(reference)) approximated = true;
  auto points = sample_symbol_curve(reference, maps, max_segments, 0, &remaining_work);
  if (maps.arcs.contains(reference) || maps.elliptic_arcs.contains(reference))
    snap_proven_curve_loop(points, reference, maps, remaining_work, depth);
  return points;
}

}  // namespace

std::string stamp_or_stable_uuid(const std::optional<std::string>& uuid, std::string_view footprint_name,
                                 std::string_view kind, std::string_view id) {
  return uuid.value_or(stable_uuid(std::string(footprint_name) + "|" + std::string(kind) + "|" + std::string(id)));
}

std::optional<std::string> derived_stamp(const std::optional<std::string>& source_stamp,
                                         std::string_view suffix) {
  if (!source_stamp) return std::nullopt;
  return stable_uuid(*source_stamp + "|" + std::string(suffix));
}

void append_footprint_curve_lines(FootprintIR& footprint, const std::string& reference,
    const DisaSymbolMaps& maps, const std::string& owner_id, const std::optional<std::string>& owner_stamp,
    const std::string& layer, double width, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_curve_segments, std::size_t& projected_identity_bytes) {
  try {
    bool approximated = false;
    std::size_t remaining_work = kGeometryMaxWork;
    const auto points = footprint_curve_points(reference, maps, max_curve_segments, diagnostics,
                                               "$.FootprintLine." + owner_id, approximated, remaining_work);
    if (points.empty()) return;
    validate_target_polyline(points);
    if (points.size() > max_curve_segments + 1) throw GeometryResourceLimit("封装图形超过分段预算");
    // 长源ID会随分段复制到IR及目标绑定；先限制复制总量，避免小XML放大内存。
    constexpr std::size_t identity_budget = 128U * 1024U * 1024U;
    const auto per_segment = 3 * owner_id.size() + layer.size() + 128;
    const auto available = identity_budget - std::min(identity_budget, projected_identity_bytes);
    if (points.size() - 1 > available / per_segment)
      throw GeometryResourceLimit("封装曲线来源身份复制超过128MiB存储预算");
    projected_identity_bytes += (points.size() - 1) * per_segment;
    for (std::size_t index = 1; index < points.size(); ++index)
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index - 1),
        .source_stamp = derived_stamp(owner_stamp, std::to_string(index - 1)),
        .start = points[index - 1], .end = points[index], .layer = layer, .width = width, .source_id = owner_id});
    if (approximated) diagnostics.push_back({"warning", "FOOTPRINT_DRAWING_APPROXIMATED",
        "曲线离散，轮廓误差不超过 0.001 mm", "$.FootprintLine." + owner_id});
  } catch (const GeometryPrecisionLimit& error) {
    diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what(), "$.FootprintLine." + owner_id));
  } catch (const GeometryResourceLimit& error) {
    diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what(), "$.FootprintLine." + owner_id));
  } catch (const std::exception& error) {
    diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what(), "$.FootprintLine." + owner_id));
  }
}

}  // namespace disa_converter::detail
