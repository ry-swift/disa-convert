#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_curve_closure.hpp"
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

CurveClosureResult normalize_silkscreen_seam(std::vector<Point2D>& points, const std::string& reference,
    const DisaSymbolMaps& maps, const std::string& layer, double width, std::size_t& remaining_work) {
  if ((layer != "F.SilkS" && layer != "B.SilkS") ||
      !std::isfinite(width) || width <= 0 || points.size() < 3 || !maps.polycurves.contains(reference)) return {};
  const auto first = points.front(), last = points.back();
  const auto gap = std::hypot(first.x - last.x, first.y - last.y);
  if (gap == 0 || gap >= width / 2 || quantize_s_expr_decimal(first.x) != quantize_s_expr_decimal(last.x) ||
      quantize_s_expr_decimal(first.y) != quantize_s_expr_decimal(last.y)) return {};
  const auto start = curve_endpoint(reference, maps, remaining_work, true);
  const auto end = curve_endpoint(reference, maps, remaining_work, false);
  if (start.computed_scale.has_value() == end.computed_scale.has_value()) return {};
  const bool move_start = start.computed_scale.has_value();
  const auto& fixed = move_start ? end : start;
  const auto anchor = move_start ? last : first;
  if (!fixed.anchor || fixed.anchor->x != anchor.x || fixed.anchor->y != anchor.y) return {};
  const auto scale = *(move_start ? start.computed_scale : end.computed_scale);
  // DISA 4001.23 §4.1.2.3 按笔画区域定义封装线；重叠丝印仅规范化机器误差级计算端。
  if (!snap_computed_ring_endpoints(points, scale, move_start)) return {};
  return {.normalized = true, .gap = gap, .displacement = gap, .bound = computed_endpoint_error_bound(scale)};
}

std::vector<Point2D> footprint_curve_points(const std::string& reference, const DisaSymbolMaps& maps,
    std::size_t max_segments, std::vector<FootprintDiagnostic>& diagnostics, const std::string& path,
    bool& approximated, std::size_t& remaining_work, bool* closed_seams_normalized,
    std::size_t depth = 0) {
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
    CurveEndpoint previous;
    for (const auto& child : polycurve->second->curves) {
      const auto used = points.empty() ? 0 : points.size() - 1;
      const auto line = maps.line_segments.find(child);
      const bool zero_line = line != maps.line_segments.end() &&
          line->second->start.x == line->second->end.x && line->second->start.y == line->second->end.y;
      const auto segment = footprint_curve_points(child, maps, std::max<std::size_t>(1, max_segments - used),
          diagnostics, path, approximated, remaining_work, closed_seams_normalized, depth + 1);
      const bool no_op = zero_line || segment.size() == 1;
      const auto start = curve_endpoint(child, maps, remaining_work, true, depth + 1);
      append_curve_segment(points, segment, max_segments, no_op, previous, start, closed_seams_normalized);
      previous = no_op ? CurveEndpoint{.anchor = start.anchor} :
          curve_endpoint(child, maps, remaining_work, false, depth + 1);
    }
    if (points.empty()) throw std::runtime_error("封装组合曲线不能为空");
    if (depth == 0 && points.size() == 1)
      throw GeometryPrecisionLimit("封装组合曲线退化为点，目标线图元不能保留拓扑");
    if (depth != 0) normalize_curve_closure(points, reference, maps, remaining_work,
        CurveClosurePolicy::PreserveSource, depth);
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
    constexpr std::size_t identity_budget = 128U * 1024U * 1024U;
    const auto per_segment = 3 * owner_id.size() + layer.size() + 128;
    const auto available = identity_budget - std::min(identity_budget, projected_identity_bytes);
    if (const auto center = point_curve_center(reference, maps, remaining_work); center && width > 0) {
      validate_target_circle(width / 2);
      if (per_segment > available) throw GeometryResourceLimit("封装曲线来源身份复制超过128MiB存储预算");
      const std::vector<Point2D> radius_line{*center, {center->x + width / 2, center->y}};
      validate_target_polyline(radius_line);
      projected_identity_bytes += per_segment;
      footprint.lines.push_back({.id = owner_id + "-0", .source_stamp = derived_stamp(owner_stamp, "0"),
          .start = *center, .end = {center->x + width / 2, center->y}, .layer = layer,
          .width = 0, .source_id = owner_id, .dot_radius = width / 2});
      diagnostics.push_back({"warning", "DISA_POINT_STROKE", "正宽零长笔画按同位置实心圆盘表达", "$.FootprintLine." + owner_id});
      return;
    }
    bool seams_normalized = false;
    auto points = footprint_curve_points(reference, maps, max_curve_segments, diagnostics,
        "$.FootprintLine." + owner_id, approximated, remaining_work,
        footprint_layer_requires_closed(layer) ? &seams_normalized : nullptr);
    if (points.empty()) return;
    const auto closure = normalize_curve_closure(points, reference, maps, remaining_work,
        footprint_layer_requires_closed(layer) ? CurveClosurePolicy::RequireClosed : CurveClosurePolicy::PreserveSource);
    const auto stroke_seam = normalize_silkscreen_seam(points, reference, maps, layer, width, remaining_work);
    validate_target_polyline(points);
    if (points.size() > max_curve_segments + 1) throw GeometryResourceLimit("封装图形超过分段预算");
    // 长源ID会随分段复制到IR及目标绑定；先限制复制总量，避免小XML放大内存。
    if (points.size() - 1 > available / per_segment)
      throw GeometryResourceLimit("封装曲线来源身份复制超过128MiB存储预算");
    projected_identity_bytes += (points.size() - 1) * per_segment;
    for (std::size_t index = 1; index < points.size(); ++index)
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index - 1),
        .source_stamp = derived_stamp(owner_stamp, std::to_string(index - 1)),
        .start = points[index - 1], .end = points[index], .layer = layer, .width = width, .source_id = owner_id});
    if (approximated) diagnostics.push_back({"warning", "FOOTPRINT_DRAWING_APPROXIMATED",
        "曲线离散，轮廓误差不超过 0.001 mm", "$.FootprintLine." + owner_id});
    if (seams_normalized) diagnostics.push_back({"warning", "DISA_COMPUTED_SEAM",
        "按闭合轮廓语义在原机器误差界内统一派生圆弧接点，原始参数及引用保留", "$.FootprintLine." + owner_id});
    const auto& normalization = closure.normalized ? closure : stroke_seam;
    if (normalization.normalized) {
      std::ostringstream message;
      message << std::scientific << std::setprecision(16)
              << (stroke_seam.normalized ? "按丝印笔画区域重叠规范化计算接缝，原间隙 " : "按轮廓闭合语义规范化计算接缝，原间隙 ")
              << normalization.gap << " mm，总位移 " << normalization.displacement << " mm，端点误差界合计 "
              << normalization.bound << " mm";
      diagnostics.push_back({"warning", stroke_seam.normalized ? "FOOTPRINT_STROKE_SEAM_NORMALIZED" :
          "FOOTPRINT_CLOSURE_NORMALIZED", message.str(), "$.FootprintLine." + owner_id});
    }
  } catch (const GeometryPrecisionLimit& error) {
    diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what(), "$.FootprintLine." + owner_id));
  } catch (const GeometryResourceLimit& error) {
    diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what(), "$.FootprintLine." + owner_id));
  } catch (const std::exception& error) {
    diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what(), "$.FootprintLine." + owner_id));
  }
}

}  // namespace disa_converter::detail
