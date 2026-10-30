#include "disa_curve_closure.hpp"
#include "disa_geometry.hpp"

#include <cmath>

namespace disa_converter::detail {
namespace {
bool same(Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; }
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
  return std::isfinite(sum) && residual == 0 ? std::optional<double>{sum} : std::nullopt;
}

SourceEndpoint source_endpoint(const std::string& reference, const DisaSymbolMaps& maps,
    bool first, std::size_t& work, std::size_t depth) {
  if (work == 0 || depth >= 128) throw GeometryResourceLimit("闭环来源检查超过引用工作量或深度预算");
  --work;
  if (const auto found = maps.line_segments.find(reference); found != maps.line_segments.end())
    return {first ? found->second->start : found->second->end};
  if (const auto found = maps.beziers.find(reference); found != maps.beziers.end()) {
    const auto& points = found->second->points;
    return points.empty() ? SourceEndpoint{} : SourceEndpoint{first ? points.front() : points.back()};
  }
  if (const auto found = maps.arcs.find(reference); found != maps.arcs.end()) {
    const auto& arc = *found->second;
    const auto angle = first ? arc.start_angle : arc.end_angle;
    SourceEndpoint result{};
    result.arc = &arc;
    result.angle = angle;
    constexpr double half_pi = 1.57079632679489661923;
    const auto quarter = std::round(angle / half_pi);
    // 只认严格四分之一周与无损代数锚点，不以邻近角度猜测闭合。
    if (quarter >= -4 && quarter <= 4 && angle == quarter * half_pi) {
      const Point2D direction[]{{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
      const auto unit = direction[(static_cast<int>(quarter) + 4) % 4];
      const auto x = exact_sum(arc.center.x, arc.radius * unit.x);
      const auto y = exact_sum(arc.center.y, arc.radius * unit.y);
      if (x && y) result.anchor = Point2D{*x, *y};
    }
    return result;
  }
  if (const auto found = maps.elliptic_arcs.find(reference); found != maps.elliptic_arcs.end()) {
    SourceEndpoint result{};
    result.elliptic_arc = found->second;
    result.angle = first ? found->second->start_angle : found->second->end_angle;
    return result;
  }
  if (const auto found = maps.circles.find(reference); found != maps.circles.end())
    return {{}, nullptr, nullptr, &found->second->id};
  if (const auto found = maps.ellipses.find(reference); found != maps.ellipses.end())
    return {{}, nullptr, nullptr, &found->second->id};
  if (const auto found = maps.rectangles.find(reference); found != maps.rectangles.end()) {
    if (found->second->width == 0 || found->second->height == 0) return {};
    return {{}, nullptr, nullptr, &found->second->id};
  }
  if (const auto found = maps.ngons.find(reference); found != maps.ngons.end())
    return {{}, nullptr, nullptr, &found->second->id};
  if (const auto found = maps.polycurves.find(reference); found != maps.polycurves.end()) {
    const auto& children = found->second->curves;
    if (!children.empty())
      // 源零长Line仍携带锚点身份，与有效采样端的计算来源分别保留。
      return source_endpoint(first ? children.front() : children.back(), maps, first, work, depth + 1);
  }
  return {};
}

bool same_source_endpoint(const SourceEndpoint& first, const SourceEndpoint& last) {
  if (first.anchor && last.anchor && same(*first.anchor, *last.anchor)) return true;
  if (first.closed_object && first.closed_object == last.closed_object) return true;
  const bool same_circle = first.arc && last.arc && same(first.arc->center, last.arc->center) &&
      first.arc->radius == last.arc->radius;
  const auto* a = first.elliptic_arc;
  const auto* b = last.elliptic_arc;
  const bool same_ellipse = a && b && same(a->center, b->center) &&
      a->radius_x == b->radius_x && a->radius_y == b->radius_y && same(a->axis_x, b->axis_x);
  if (!same_circle && !same_ellipse) return false;
  constexpr double tau = 6.28318530717958647692;
  const auto first_plus_turn = exact_sum(first.angle, tau);
  const auto last_plus_turn = exact_sum(last.angle, tau);
  return first.angle == last.angle || (last_plus_turn && first.angle == *last_plus_turn) ||
      (first_plus_turn && last.angle == *first_plus_turn);
}

bool rounded_same(Point2D a, Point2D b) {
  return quantize_s_expr_decimal(a.x) == quantize_s_expr_decimal(b.x) &&
      quantize_s_expr_decimal(a.y) == quantize_s_expr_decimal(b.y);
}
}  // namespace

bool footprint_layer_requires_closed(std::string_view layer) {
  return layer == "ComponentBodyLayer" || layer == "ComponentOutlineLayer" ||
      layer == "ComponentCavityLayer" || layer == "PinSolderingLayer";
}

void append_curve_segment(std::vector<Point2D>& points, ArrayView<Point2D> segment,
    std::size_t max_segments, bool source_noop, CurveEndpoint previous, CurveEndpoint next,
    bool* closed_seams_normalized) {
  const bool conflict = previous.anchor && next.anchor && !same(*previous.anchor, *next.anchor);
  // 仅声明为闭合轮廓/面的实例可按原机器误差界处理派生圆弧锚；显式直线锚仍不可移动。
  if (closed_seams_normalized && conflict) {
    if (previous.computed_scale) previous.anchor.reset();
    if (next.computed_scale) next.anchor.reset();
  }
  append_connected(points, segment, max_segments, source_noop, previous.computed_scale,
      next.computed_scale, previous.anchor, next.anchor);
  if (closed_seams_normalized && conflict) *closed_seams_normalized = true;
}

std::optional<Point2D> curve_source_anchor(const std::string& reference, const DisaSymbolMaps& maps,
    bool first, std::size_t& work, std::size_t depth) {
  return source_endpoint(reference, maps, first, work, depth).anchor;
}

CurveClosureResult normalize_curve_closure(std::vector<Point2D>& points, const std::string& reference,
    const DisaSymbolMaps& maps, std::size_t& work, CurveClosurePolicy policy, std::size_t depth) {
  if (points.size() < 2) return {};
  auto first = source_endpoint(reference, maps, true, work, depth);
  auto last = source_endpoint(reference, maps, false, work, depth);
  const bool proven = same_source_endpoint(first, last);
  const bool computed_closed = same(points.front(), points.back());
  const bool auto_face = policy == CurveClosurePolicy::AutoCloseFace;
  const bool required = policy == CurveClosurePolicy::RequireClosed;
  CurveClosureResult result;
  result.gap = std::hypot(points.back().x - points.front().x, points.back().y - points.front().y);
  if (!proven && !auto_face && !required && computed_closed &&
      (first.arc || last.arc || first.elliptic_arc || last.elliptic_arc))
    throw GeometryPrecisionLimit("计算端点发生碰撞，无法证明源曲线具有闭环身份");
  if (!proven && !required && !auto_face) return result;
  const auto unavailable = [&]() -> CurveClosureResult {
    if (auto_face) return result;
    if (proven || rounded_same(points.front(), points.back()))
      throw GeometryPrecisionLimit("闭环接缝无法在计算端点机器误差界内规范化");
    throw std::runtime_error("元件轮廓层的线条必须闭合，源首尾端点不一致");
  };
  if (first.anchor && last.anchor && !same(*first.anchor, *last.anchor)) {
    if (required || auto_face) {
      if (first.arc) first.anchor.reset();
      if (last.arc) last.anchor.reset();
    }
    if (first.anchor && last.anchor) return unavailable();
  }
  const auto begin = curve_endpoint(reference, maps, work, true, depth);
  const auto end = curve_endpoint(reference, maps, work, false, depth);
  const auto anchor = first.anchor ? *first.anchor : last.anchor ? *last.anchor :
      end.computed_scale ? points.front() : points.back();
  const auto first_move = std::hypot(anchor.x - points.front().x, anchor.y - points.front().y);
  const auto last_move = std::hypot(anchor.x - points.back().x, anchor.y - points.back().y);
  const auto eligible = [&](Point2D point, const CurveEndpoint& endpoint) {
    return same(point, anchor) || (endpoint.computed_scale &&
        within_computed_endpoint_error(point, anchor, *endpoint.computed_scale));
  };
  if (!eligible(points.front(), begin) || !eligible(points.back(), end)) return unavailable();
  if (first_move || last_move) {
    if (points.size() < 3 ||
        (!same(points.front(), points[1]) && same(anchor, points[1])) ||
        (!same(points.back(), points[points.size() - 2]) && same(anchor, points[points.size() - 2]))) {
      if (auto_face) return result;
      throw GeometryPrecisionLimit("闭环接缝规范化会压塌真实非零邻边");
    }
  }
  result.displacement = first_move + last_move;
  if (0.0009 + result.displacement + std::sqrt(2.0) * 0.5 / kSExprDecimalScale + 0.00002 > kGeometryTolerance)
    return unavailable();
  if (first_move) result.bound += computed_endpoint_error_bound(*begin.computed_scale);
  if (last_move) result.bound += computed_endpoint_error_bound(*end.computed_scale);
  points.front() = points.back() = anchor;
  result.normalized = (required || auto_face) && !proven;
  return result;
}
}  // namespace disa_converter::detail
