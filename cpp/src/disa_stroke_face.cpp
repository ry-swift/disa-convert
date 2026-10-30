#include "disa_stroke_face.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
DisaFaceGeometry arc_stroke_face(const DisaSymbolArcRecord& arc, double width, std::size_t max_segments) {
  constexpr double pi = 3.14159265358979323846;
  if (!std::isfinite(width) || width <= 0) throw std::runtime_error("Stroke宽度必须为正有限值");
  const auto angles = normalize_arc_angles(arc.start_angle, arc.end_angle, arc.radius, arc.center);
  const auto half = width / 2;
  if (half >= arc.radius) throw GeometryUnsupported("圆弧Stroke内侧偏移退化，尚无等价面积证明");
  if (!angles.full_circle && std::abs(angles.sweep) > pi)
    throw GeometryUnsupported("大于半周的开放Stroke端帽相交关系尚无等价面积证明");
  validate_target_circle(half);
  DisaFaceGeometry face{};
  face.approximated = true;
  if (angles.full_circle) {
    face.outline = sample_arc(arc.center, arc.radius + half, 0, 2 * pi, max_segments);
    face.outline.back() = face.outline.front();
    if (face.outline.size() >= max_segments) throw GeometryResourceLimit("Stroke内外环耗尽分段预算");
    auto hole = sample_arc(arc.center, arc.radius - half, 0, 2 * pi, max_segments - face.outline.size() + 1);
    hole.back() = hole.front();
    face.holes.push_back(std::move(hole));
    return face;
  }
  // 正向外弧、半圆端帽、反向内弧构成真实偏移面；负向源轨迹的面积与其反向相同。
  const auto begin = angles.sweep > 0 ? angles.start : angles.start + angles.sweep;
  const auto end = begin + std::abs(angles.sweep);
  const auto append_arc = [&](Point2D center, double radius, double a, double b) {
    auto points = sample_arc(center, radius, a, b, max_segments);
    if (!face.outline.empty()) {
      if (!within_computed_endpoint_error(points.front(), face.outline.back(),
          std::max({std::abs(center.x), std::abs(center.y), radius})))
        throw GeometryPrecisionLimit("Stroke相切接缝超出计算误差界");
      points.front() = face.outline.back();
    }
    if (face.outline.size() + points.size() > max_segments + 2)
      throw GeometryResourceLimit("Stroke边界耗尽分段预算");
    face.outline.insert(face.outline.end(), points.begin() + (face.outline.empty() ? 0 : 1), points.end());
  };
  append_arc(arc.center, arc.radius + half, begin, end);
  append_arc(circle_point(arc.center, arc.radius, end), half, end, end + pi);
  append_arc(arc.center, arc.radius - half, end, begin);
  append_arc(circle_point(arc.center, arc.radius, begin), half, begin + pi, begin + 2 * pi);
  if (!within_computed_endpoint_error(face.outline.back(), face.outline.front(),
      std::max({std::abs(arc.center.x), std::abs(arc.center.y), arc.radius + half})))
    throw GeometryPrecisionLimit("Stroke闭合接缝超出计算误差界");
  face.outline.back() = face.outline.front();
  return face;
}
}
