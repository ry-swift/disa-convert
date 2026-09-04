#include "footprint_geometry.hpp"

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

Point2D arc_point(const DisaArcRecord& arc, double angle) {
  return {.x = arc.center.x + arc.radius * std::cos(angle), .y = arc.center.y + arc.radius * std::sin(angle)};
}

FootprintDiagnostic blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}

void append_rectangle_lines(FootprintIR& footprint, const DisaRectangleRecord& rectangle,
                            const std::string& owner_id, const std::optional<std::string>& owner_stamp,
                            const std::string& layer, double width) {
  const double cosine = std::cos(rectangle.rotation);
  const double sine = std::sin(rectangle.rotation);
  const auto point = [&](double x, double y) {
    return Point2D{.x = rectangle.position.x + x * cosine - y * sine,
                   .y = rectangle.position.y + x * sine + y * cosine};
  };
  const double half_width = rectangle.width / 2.0;
  const double half_height = rectangle.height / 2.0;
  const std::array<Point2D, 4> corners{point(-half_width, -half_height), point(half_width, -half_height),
                                       point(half_width, half_height), point(-half_width, half_height)};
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
                         std::optional<std::string> owner_stamp, std::string layer, double width) {
  constexpr std::size_t kSegments = 16U;
  Point2D previous = arc_point(arc, arc.start_angle);
  const double delta = arc.end_angle - arc.start_angle;
  for (std::size_t index = 1; index <= kSegments; ++index) {
    const double t = static_cast<double>(index) / static_cast<double>(kSegments);
    const Point2D next = arc_point(arc, arc.start_angle + delta * t);
    footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index - 1U),
                               .source_stamp = derived_stamp(owner_stamp, std::to_string(index - 1U)),
                               .start = previous,
                               .end = next,
                               .layer = layer,
                               .width = width});
    previous = next;
  }
}

void append_circle_segments(FootprintIR& footprint, const DisaCircleRecord& circle, std::string owner_id,
                            std::optional<std::string> owner_stamp, std::string layer, double width) {
  DisaArcRecord arc{.id = circle.id,
                    .center = circle.center,
                    .radius = circle.radius,
                    .start_angle = 0.0,
                    .end_angle = 2.0 * 3.14159265358979323846};
  append_arc_segments(footprint, arc, std::move(owner_id), std::move(owner_stamp), std::move(layer), width);
}

void append_polycurve_lines(FootprintIR& footprint, const DisaPolycurveRecord& polycurve,
                            const std::unordered_map<std::string, const DisaLineSegmentRecord*>& segments,
                            const std::unordered_map<std::string, const DisaArcRecord*>& arcs,
                            const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
                            std::string owner_id, std::optional<std::string> owner_stamp, std::string layer,
                            double width, std::vector<FootprintDiagnostic>& diagnostics) {
  for (std::size_t index = 0; index < polycurve.curves.size(); ++index) {
    const auto& reference = polycurve.curves[index];
    const auto stamp = polycurve.curves.size() == 1U ? owner_stamp : derived_stamp(owner_stamp, std::to_string(index));
    if (const auto segment = segments.find(reference); segment != segments.end()) {
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index),
                                 .source_stamp = stamp,
                                 .start = segment->second->start,
                                 .end = segment->second->end,
                                 .layer = layer,
                                 .width = width});
    } else if (const auto arc = arcs.find(reference); arc != arcs.end()) {
      append_arc_segments(footprint, *arc->second, owner_id + "-" + std::to_string(index), stamp, layer, width);
    } else if (const auto rectangle = rectangles.find(reference); rectangle != rectangles.end()) {
      append_rectangle_lines(footprint, *rectangle->second, owner_id + "-" + std::to_string(index), stamp,
                             layer, width);
    } else {
      diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                     "DFOO Polycurve2D references a missing supported curve geometry: " + reference,
                                     "$.Polycurve2D." + polycurve.id + ".Curve"));
    }
  }
}

}  // namespace disa_converter::detail
