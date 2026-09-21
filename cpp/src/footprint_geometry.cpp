#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>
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

void append_rectangle_lines(FootprintIR& footprint, const DisaRectangleRecord& rectangle,
                            const std::string& owner_id, const std::optional<std::string>& owner_stamp,
                            const std::string& layer, double width) {
  // 历史封装图形以 Position 为中心；保留其坐标约定，符号矩形仍使用标准左上角。
  const auto half_x = rectangle.width / 2, half_y = rectangle.height / 2;
  const std::array<Point2D, 4> corners{
      rotate_translate({-half_x, -half_y}, rectangle.position, rectangle.rotation),
      rotate_translate({half_x, -half_y}, rectangle.position, rectangle.rotation),
      rotate_translate({half_x, half_y}, rectangle.position, rectangle.rotation),
      rotate_translate({-half_x, half_y}, rectangle.position, rectangle.rotation)};
  for (std::size_t index = 0; index < corners.size(); ++index) {
    footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index),
                               .source_stamp = derived_stamp(owner_stamp, std::to_string(index)),
                               .start = corners[index],
                               .end = corners[(index + 1U) % corners.size()],
                               .layer = layer,
                               .width = width});
  }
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

void append_arc_segments(FootprintIR& footprint, const DisaArcRecord& arc, std::string owner_id,
                         std::optional<std::string> owner_stamp, std::string layer, double width, std::vector<FootprintDiagnostic>& diagnostics) {
  if (layer != "F.SilkS" && layer != "B.SilkS" && layer != "F.Fab" && layer != "B.Fab" &&
      layer != "Dwgs.User" && layer != "ComponentOutlineLayer" && layer != "ComponentBodyLayer") {
    diagnostics.push_back({"warning", "DFOO_LEGACY_LAYER_CURVE",
        "沿用历史层曲线折线投影，制造层需复核近似轮廓", "$.FootprintLine." + owner_id});
  }
  try {
    const auto points = sample_arc(arc.center, arc.radius, arc.start_angle, arc.end_angle);
    for (std::size_t index = 1; index < points.size(); ++index)
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index - 1),
        .source_stamp = derived_stamp(owner_stamp, std::to_string(index - 1)),
        .start = points[index - 1], .end = points[index], .layer = layer, .width = width});
    diagnostics.push_back({"warning", "FOOTPRINT_DRAWING_APPROXIMATED",
        "曲线离散，轮廓误差不超过 0.001 mm", "$.FootprintLine." + owner_id});
  } catch (const std::exception& error) {
    diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what(), "$.FootprintLine." + owner_id));
  }
}

void append_circle_segments(FootprintIR& footprint, const DisaCircleRecord& circle, std::string owner_id,
                            std::optional<std::string> owner_stamp, std::string layer, double width, std::vector<FootprintDiagnostic>& diagnostics) {
  DisaArcRecord arc{.id = circle.id,
                    .center = circle.center,
                    .radius = circle.radius,
                    .start_angle = 0.0,
                    .end_angle = 2.0 * 3.14159265358979323846};
  append_arc_segments(footprint, arc, std::move(owner_id), std::move(owner_stamp), std::move(layer), width, diagnostics);
}

void append_polycurve_lines(FootprintIR& footprint, const DisaPolycurveRecord& polycurve,
                            const std::unordered_map<std::string, const DisaLineSegmentRecord*>& segments,
                            const std::unordered_map<std::string, const DisaArcRecord*>& arcs,
                            const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
                            std::string owner_id, std::optional<std::string> owner_stamp, std::string layer,
                            double width, std::vector<FootprintDiagnostic>& diagnostics) {
  const auto first_line = footprint.lines.size();
  std::optional<Point2D> previous;
  if (polycurve.curves.empty()) {
    diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", "组合曲线不得为空", "$.Polycurve2D." + polycurve.id));
    return;
  }
  for (std::size_t index = 0; index < polycurve.curves.size(); ++index) {
    const auto& reference = polycurve.curves[index];
    std::optional<Point2D> start, end;
    if (const auto segment = segments.find(reference); segment != segments.end()) {
      start = segment->second->start; end = segment->second->end;
    } else if (const auto arc = arcs.find(reference); arc != arcs.end()) {
      start = circle_point(arc->second->center, arc->second->radius, arc->second->start_angle);
      end = circle_point(arc->second->center, arc->second->radius, arc->second->end_angle);
    }
    if (previous && start && std::hypot(previous->x - start->x, previous->y - start->y) > 1e-9) {
      diagnostics.push_back({"warning", "DFOO_DISCONNECTED_CURVES",
          "历史组合图形含不连续曲线，逐段保留且不补连线", "$.Polycurve2D." + polycurve.id});
    }
    previous = end;
    const auto stamp = polycurve.curves.size() == 1U ? owner_stamp : derived_stamp(owner_stamp, std::to_string(index));
    if (const auto segment = segments.find(reference); segment != segments.end()) {
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index),
                                 .source_stamp = stamp,
                                 .start = segment->second->start,
                                 .end = segment->second->end,
                                 .layer = layer,
                                 .width = width});
    } else if (const auto arc = arcs.find(reference); arc != arcs.end()) {
      append_arc_segments(footprint, *arc->second, owner_id + "-" + std::to_string(index), stamp, layer, width, diagnostics);
    } else if (const auto rectangle = rectangles.find(reference); rectangle != rectangles.end()) {
      append_rectangle_lines(footprint, *rectangle->second, owner_id + "-" + std::to_string(index), stamp,
                             layer, width);
    } else {
      diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                     "DFOO Polycurve2D references a missing supported curve geometry: " + reference,
                                     "$.Polycurve2D." + polycurve.id + ".Curve"));
    }
    if (footprint.lines.size() - first_line > kGeometryMaxSegments) {
      diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", "组合曲线超过 4096 段上限", "$.Polycurve2D." + polycurve.id));
      return;
    }
  }
}

std::optional<Point2D> drill_size_from_stack(
    const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    std::vector<FootprintDiagnostic>& diagnostics) {
  if (!stack.drill) return std::nullopt;
  const auto& drill = *stack.drill;
  const bool offset = !drill.positions.empty() &&
                      (drill.positions.front().x != 0 || drill.positions.front().y != 0);
  // ponytail: 历史单孔偏移仅在 0.001 mm 内近似归零；更大偏移须支持目标孔位置字段。
  const bool legacy_offset = offset && stack.pad_stack_type == "BlindBuriedVia" &&
      std::hypot(drill.positions.front().x, drill.positions.front().y) <= 0.001;
  if (drill.positions.size() > 1 || (offset && !legacy_offset) ||
      (drill.hole_tolerance && (drill.hole_tolerance->x != 0 || drill.hole_tolerance->y != 0)) || drill.figure) {
    diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED",
        "孔阵列、偏移孔、孔公差或钻孔符号尚无已证实的 GFTP 表达", "$.PadStack." + stack.id + ".Drill"));
    return std::nullopt;
  }
  if (legacy_offset) diagnostics.push_back({"warning", "DFOO_DRILL_OFFSET_APPROXIMATED",
      "历史单孔偏移按原实现归零，偏差不超过 0.001 mm", "$.PadStack." + stack.id + ".Drill"});
  if (const auto circle = circles.find(stack.drill->hole_shape); circle != circles.end()) {
    if (circle->second->center.x != 0 || circle->second->center.y != 0) {
      diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "偏移孔不可丢弃孔中心",
                                     "$.PadStack." + stack.id + ".Drill.HoleShape"));
      return std::nullopt;
    }
    const double diameter = circle->second->radius * 2.0;
    return Point2D{.x = diameter, .y = diameter};
  }
  if (const auto rectangle = rectangles.find(stack.drill->hole_shape); rectangle != rectangles.end()) {
    const auto& r = *rectangle->second;
    constexpr double tolerance = 1e-6;
    double rotation = std::fmod(r.rotation, 3.14159265358979323846);
    if (rotation < 0) rotation += 3.14159265358979323846;
    const bool quarter_turn = std::abs(rotation - 3.14159265358979323846 / 2) <= tolerance;
    if (std::abs(r.position.x) > tolerance || std::abs(r.position.y) > tolerance ||
        (!quarter_turn && std::abs(rotation) > tolerance)) {
      diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE", "不支持偏移或非直角矩形孔",
                                     "$.PadStack." + stack.id + ".Drill.HoleShape"));
      return std::nullopt;
    }
    // 复用 07b0a52 的半尺寸槽孔约定；这是历史兼容近似，不宣称矩形与槽孔等价。
    Point2D size{r.width * 2, r.height * 2};
    if (quarter_turn) std::swap(size.x, size.y);
    diagnostics.push_back({"warning", "DFOO_RECTANGULAR_DRILL_APPROXIMATED",
        "矩形孔按历史半尺寸约定投影为槽孔，直角旋转交换宽高", "$.PadStack." + stack.id + ".Drill"});
    return size;
  }

  diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE",
                                 "DFOO PadStack drill must reference Circle2D or Rectangle geometry.",
                                 "$.PadStack." + stack.id + ".Drill.HoleShape"));
  return std::nullopt;
}

void append_region_lines(FootprintIR& footprint, const DisaFootprintRegionRecord& region,
                         const DisaFootprintRecordSet& records, const std::string& layer,
                         std::vector<FootprintDiagnostic>& diagnostics) {
  const auto polygon = std::find_if(records.polygons.begin(), records.polygons.end(),
                                  [&](const auto& p) { return p.id == region.shape; });
  if (polygon == records.polygons.end()) {
    diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE", "区域缺少 Polygon2D", "$.FootprintRegion." + region.id));
    return;
  }
  std::unordered_map<std::string, const DisaLineSegmentRecord*> segments;
  std::unordered_map<std::string, const DisaArcRecord*> arcs;
  std::unordered_map<std::string, const DisaRectangleRecord*> rectangles;
  for (const auto& r : records.line_segments) segments.emplace(r.id, &r);
  for (const auto& r : records.arcs) arcs.emplace(r.id, &r);
  for (const auto& r : records.rectangles) rectangles.emplace(r.id, &r);
  const auto stamp = stamp_or_stable_uuid(region.uuid, footprint.name, "region", region.id);
  const auto contour = [&](const std::string& ref, const std::string& suffix) {
    const auto poly = std::find_if(records.polycurves.begin(), records.polycurves.end(), [&](const auto& p) { return p.id == ref; });
    const auto circle = std::find_if(records.circles.begin(), records.circles.end(), [&](const auto& c) { return c.id == ref; });
    const auto contour_stamp = suffix.empty() ? std::optional<std::string>(stamp) : derived_stamp(stamp, suffix);
    if (poly != records.polycurves.end())
      append_polycurve_lines(footprint, *poly, segments, arcs, rectangles, region.id + suffix, contour_stamp, layer, 0.01, diagnostics);
    else if (circle != records.circles.end())
      append_circle_segments(footprint, *circle, region.id + suffix, contour_stamp, layer, 0.01, diagnostics);
    else diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE", "区域轮廓缺少几何: " + ref, "$.Polygon2D." + polygon->id));
  };
  contour(polygon->outline, "");
  for (std::size_t i = 0; i < polygon->holes.size(); ++i) contour(polygon->holes[i], "-hole-" + std::to_string(i));
  diagnostics.push_back({"warning", "DFOO_REGION_OUTLINE_ONLY",
      "历史区域仅输出轮廓线，不保留填充、禁布或限布语义: " + region.region_type, "$.FootprintRegion." + region.id});
}

}  // namespace disa_converter::detail
