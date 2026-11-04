#include "disa_stroke_face.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
namespace {
constexpr double pi = 3.14159265358979323846;
void charge(std::size_t& work, std::size_t count = 1) {
  if (count > work) throw GeometryResourceLimit("Stroke距离集超过共享工作预算");
  work -= count;
}
}

DisaFaceGeometry general_stroke_face(const DisaStrokeRecord& stroke, const DisaSymbolMaps& maps,
                                    std::size_t max_segments, std::size_t& work) {
  if (!std::isfinite(stroke.width) || stroke.width <= 0)
    throw std::runtime_error("Stroke宽度必须为正有限值");
  const auto radius = stroke.width / 2;
  validate_target_circle(radius);
  // 距离集对中心线Hausdorff误差不放大；两级采样合计0.0007mm，余量留给量化和接点。
  constexpr double error = 0.00035;
  auto points = sample_symbol_curve(stroke.curve, maps, max_segments, 0, &work, nullptr, error);
  if (points.size() > std::sqrt(static_cast<double>(work) / 8) + 1)
    throw GeometryResourceLimit("Stroke中心线展开后的边界并集超过工作预算");
  points.erase(std::unique(points.begin(), points.end(), [](Point2D a, Point2D b) {
    return a.x == b.x && a.y == b.y;
  }), points.end());
  if (points.size() > 2) {
    const auto origin = points.front();
    const long double dx = points[1].x - origin.x, dy = points[1].y - origin.y;
    auto low = points.front(), high = points.front();
    long double low_projection = 0, high_projection = 0;
    bool linear = true;
    for (const auto p : points) {
      charge(work);
      const long double x = p.x - origin.x, y = p.y - origin.y;
      linear = linear && dx * y == dy * x;
      const auto projection = x * dx + y * dy;
      if (projection < low_projection) { low = p; low_projection = projection; }
      if (projection > high_projection) { high = p; high_projection = projection; }
    }
    // Stroke是距离集合，共线回走的重复参数轨迹不产生第二层铜或微小轮廓边。
    if (linear) points = {low, high};
  }
  if (points.size() == 1) {
    DisaFaceGeometry face{sample_arc(points.front(), radius, 0, 2 * pi, max_segments, error), {}};
    face.approximated = true;
    return face;
  }
  if (points.size() == 2) {
    const auto a = points.front(), b = points.back();
    const auto angle = std::atan2(b.y - a.y, b.x - a.x);
    auto ring = sample_arc(b, radius, angle - pi / 2, angle + pi / 2, max_segments, error);
    auto cap = sample_arc(a, radius, angle + pi / 2, angle + 3 * pi / 2, max_segments, error);
    if (ring.size() + cap.size() > max_segments)
      throw GeometryResourceLimit("共线Stroke轮廓超过分段预算");
    ring.insert(ring.end(), cap.begin(), cap.end()); ring.push_back(ring.front());
    DisaFaceGeometry face{std::move(ring), {}};
    face.approximated = true;
    return face;
  }
  const bool closed = points.front().x == points.back().x && points.front().y == points.back().y;
  std::vector<DisaFaceGeometry> faces;
  std::vector<double> angles;
  for (std::size_t i = 1; i < points.size(); ++i) {
    charge(work);
    const auto a = points[i - 1], b = points[i];
    const auto angle = std::atan2(b.y - a.y, b.x - a.x);
    angles.push_back(angle);
    const Point2D offset{-radius * std::sin(angle), radius * std::cos(angle)};
    faces.push_back({{{a.x + offset.x, a.y + offset.y}, {a.x - offset.x, a.y - offset.y},
        {b.x - offset.x, b.y - offset.y}, {b.x + offset.x, b.y + offset.y},
        {a.x + offset.x, a.y + offset.y}}, {}});
  }
  const auto sector = [&](Point2D center, double begin, double end) {
    auto arc = sample_arc(center, radius, begin, end, max_segments, error);
    charge(work, arc.size());
    std::vector<Point2D> ring{center};
    ring.insert(ring.end(), arc.begin(), arc.end());
    ring.push_back(center);
    faces.push_back({std::move(ring), {}});
  };
  if (!closed) {
    sector(points.front(), angles.front() + pi / 2, angles.front() + 3 * pi / 2);
    sector(points.back(), angles.back() - pi / 2, angles.back() + pi / 2);
  }
  for (std::size_t i = closed ? 0 : 1; i < angles.size(); ++i) {
    charge(work);
    const auto before = angles[(i + angles.size() - 1) % angles.size()], after = angles[i];
    const auto turn = std::remainder(after - before, 2 * pi);
    if (turn == 0) continue;
    const auto begin = before + (turn > 0 ? -pi / 2 : pi / 2);
    sector(points[i], begin, begin + turn);
  }
  return union_stroke_faces(faces, max_segments, work);
}

DisaFaceGeometry arc_stroke_face(const DisaSymbolArcRecord& arc, double width, std::size_t max_segments) {
  constexpr double pi = 3.14159265358979323846;
  if (!std::isfinite(width) || width <= 0) throw std::runtime_error("Stroke宽度必须为正有限值");
  const auto angles = normalize_arc_angles(arc.start_angle, arc.end_angle, arc.radius, arc.center);
  const auto half = width / 2;
  const bool joined_caps = std::abs(angles.sweep) > pi &&
      arc.radius * std::sin(std::abs(angles.sweep) / 2) <= half;
  validate_target_circle(half);
  DisaFaceGeometry face{};
  face.approximated = true;
  if (angles.full_circle) {
    face.outline = sample_arc(arc.center, arc.radius + half, 0, 2 * pi, max_segments);
    face.outline.back() = face.outline.front();
    if (half >= arc.radius) return face;
    if (face.outline.size() >= max_segments) throw GeometryResourceLimit("Stroke内外环耗尽分段预算");
    auto hole = sample_arc(arc.center, arc.radius - half, 0, 2 * pi, max_segments - face.outline.size() + 1);
    hole.back() = hole.front();
    face.holes.push_back(std::move(hole));
    return face;
  }
  // 正向外弧、半圆端帽、反向内弧构成真实偏移面；负向源轨迹的面积与其反向相同。
  const auto begin = angles.sweep > 0 ? angles.start : angles.start + angles.sweep;
  const auto end = begin + std::abs(angles.sweep);
  const auto append_arc = [&](std::vector<Point2D>& ring, Point2D center, double radius, double a, double b) {
    auto points = sample_arc(center, radius, a, b, max_segments);
    if (!ring.empty()) {
      if (!within_computed_endpoint_error(points.front(), ring.back(),
          std::max({std::abs(center.x), std::abs(center.y), radius})))
        throw GeometryPrecisionLimit("Stroke相切接缝超出计算误差界");
      points.front() = ring.back();
    }
    if (ring.size() + points.size() > max_segments + 2)
      throw GeometryResourceLimit("Stroke边界耗尽分段预算");
    ring.insert(ring.end(), points.begin() + (ring.empty() ? 0 : 1), points.end());
  };
  append_arc(face.outline, arc.center, arc.radius + half, begin, end);
  if (half >= arc.radius || joined_caps) {
    // 端点圆交叠时按两个交点分别封外环和内洞；非正内偏移半径只保留外环。
    const auto middle = (begin + end) / 2, sweep = end - begin;
    const auto span = arc.radius * std::sin(sweep / 2);
    const auto height = std::sqrt(std::max(0.0, (half - span) * (half + span)));
    const auto distance = arc.radius * std::cos(sweep / 2) - height;
    const Point2D meeting{arc.center.x + distance * std::cos(middle),
                          arc.center.y + distance * std::sin(middle)};
    const auto first = circle_point(arc.center, arc.radius, begin), last = circle_point(arc.center, arc.radius, end);
    auto last_angle = std::atan2(meeting.y - last.y, meeting.x - last.x);
    while (last_angle < end) last_angle += 2 * pi;
    auto first_angle = std::atan2(meeting.y - first.y, meeting.x - first.x);
    while (first_angle > begin + 2 * pi) first_angle -= 2 * pi;
    while (first_angle < begin) first_angle += 2 * pi;
    append_arc(face.outline, last, half, end, last_angle);
    face.outline.back() = meeting;
    append_arc(face.outline, first, half, first_angle, begin + 2 * pi);
    if (!within_computed_endpoint_error(face.outline.back(), face.outline.front(),
          std::max({1.0, std::abs(arc.center.x), std::abs(arc.center.y), arc.radius + half})))
      throw GeometryPrecisionLimit("宽圆弧Stroke闭合接缝超出计算误差界");
    face.outline.back() = face.outline.front();
    if (half < arc.radius) {
      const auto inner_distance = arc.radius * std::cos(sweep / 2) + height;
      const Point2D inside{arc.center.x + inner_distance * std::cos(middle),
                           arc.center.y + inner_distance * std::sin(middle)};
      auto last_inner = std::atan2(inside.y - last.y, inside.x - last.x);
      while (last_inner < end) last_inner += 2 * pi;
      auto first_inner = std::atan2(inside.y - first.y, inside.x - first.x);
      while (first_inner < begin + pi) first_inner += 2 * pi;
      while (first_inner > begin + 3 * pi) first_inner -= 2 * pi;
      std::vector<Point2D> hole;
      append_arc(hole, arc.center, arc.radius - half, begin, end);
      append_arc(hole, last, half, end + pi, last_inner);
      hole.back() = inside;
      append_arc(hole, first, half, first_inner, begin + pi);
      if (!within_computed_endpoint_error(hole.back(), hole.front(),
            std::max({1.0, std::abs(arc.center.x), std::abs(arc.center.y), arc.radius + half})))
        throw GeometryPrecisionLimit("圆弧Stroke内洞闭合接缝超出计算误差界");
      hole.back() = hole.front();
      if (hole.size() + face.outline.size() > max_segments + 2)
        throw GeometryResourceLimit("圆弧Stroke内外环耗尽分段预算");
      face.holes.push_back(std::move(hole));
      face.point_contacts = height == 0;
    }
    return face;
  }
  append_arc(face.outline, circle_point(arc.center, arc.radius, end), half, end, end + pi);
  append_arc(face.outline, arc.center, arc.radius - half, end, begin);
  append_arc(face.outline, circle_point(arc.center, arc.radius, begin), half, begin + pi, begin + 2 * pi);
  if (!within_computed_endpoint_error(face.outline.back(), face.outline.front(),
      std::max({std::abs(arc.center.x), std::abs(arc.center.y), arc.radius + half})))
    throw GeometryPrecisionLimit("Stroke闭合接缝超出计算误差界");
  face.outline.back() = face.outline.front();
  return face;
}
}
