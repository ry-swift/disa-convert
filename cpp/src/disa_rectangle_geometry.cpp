#include "disa_rectangle_geometry.hpp"
#include "disa_standard.hpp"

#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
namespace {
constexpr double pi = 3.14159265358979323846;
bool same(Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; }
}  // namespace

std::array<DisaRectangleCorner, 4> read_rectangle_corners(const DisaXmlDocument& doc, std::size_t node,
    std::span<const std::string> names) {
  std::array<DisaRectangleCorner, 4> result{};
  constexpr std::string_view fields[]{"ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"};
  for (std::size_t i = 0; i < result.size(); ++i) {
    const auto value = disa_xml_text(doc, node, fields[i], names);
    if (!value) continue;
    const auto legacy = legacy_rectangle_chamfer_type("Rectangle", fields[i], *value);
    const auto type = legacy.empty() ? std::string_view(*value) : legacy;
    if (type == "Elliptic") result[i] = DisaRectangleCorner::Elliptic;
    else if (type == "LineSgement") result[i] = DisaRectangleCorner::LineSegment;
  }
  return result;
}

bool rectangle_has_chamfer(const DisaSymbolRectangleRecord& r) {
  return r.chamfer_x > 0 && r.chamfer_y > 0 &&
      std::any_of(r.corners.begin(), r.corners.end(), [](auto corner) {
        return corner != DisaRectangleCorner::Sharp;
      });
}

void validate_rectangle_chamfer(const DisaSymbolRectangleRecord& r) {
  if (!std::isfinite(r.chamfer_x) || !std::isfinite(r.chamfer_y) || r.chamfer_x < 0 || r.chamfer_y < 0)
    throw std::runtime_error("矩形倒角尺寸必须为有限非负数");
  if (!rectangle_has_chamfer(r)) return;
  const auto active = [&](std::size_t index) { return r.corners[index] != DisaRectangleCorner::Sharp ? 1 : 0; };
  if ((active(0) + active(1)) * r.chamfer_x > r.width ||
      (active(2) + active(3)) * r.chamfer_x > r.width ||
      (active(0) + active(3)) * r.chamfer_y > r.height ||
      (active(1) + active(2)) * r.chamfer_y > r.height)
    throw std::runtime_error("相邻矩形倒角超出边长，不能保持简单闭合轮廓");
}

std::vector<Point2D> rectangle_outline(const DisaSymbolRectangleRecord& r,
    std::size_t max_segments, std::size_t* remaining_work) {
  validate_geometry_segments(max_segments);
  validate_rectangle_chamfer(r);
  const auto corners = rectangle_corners(r.position, r.width, r.height, r.rotation);
  if (!rectangle_has_chamfer(r)) {
    if (max_segments < 4) throw GeometryResourceLimit("矩形轮廓超过曲线分段预算");
    std::vector<Point2D> points(corners.begin(), corners.end());
    points.push_back(points.front());
    if (r.width > 0 && r.height > 0) {
      try { validate_simple_polygon(points, remaining_work); }
      catch (const GeometryResourceLimit&) { throw; }
      catch (const std::runtime_error& e) {
        throw GeometryPrecisionLimit(std::string("矩形计算或量化不能保留二维轮廓: ") + e.what());
      }
    }
    return points;
  }
  const auto required = std::ceil((pi / 2) * std::sqrt(std::max(r.chamfer_x, r.chamfer_y) / (8 * 0.0009)));
  if (!std::isfinite(required)) throw GeometryResourceLimit("矩形圆角超过曲线分段预算");
  const auto elliptic_count = static_cast<std::size_t>(
      std::count(r.corners.begin(), r.corners.end(), DisaRectangleCorner::Elliptic));
  if (elliptic_count && required > static_cast<double>(max_segments))
    throw GeometryResourceLimit("矩形圆角超过曲线分段预算");
  const auto elliptic_segments = elliptic_count ? std::max<std::size_t>(1, static_cast<std::size_t>(required)) : 1;
  std::size_t local_work = kGeometryMaxWork;
  auto& work = remaining_work ? *remaining_work : local_work;
  std::vector<Point2D> points;
  Point2D first_local{}, previous_local{};
  const auto append = [&](Point2D local) {
    if (work == 0) throw GeometryResourceLimit("矩形圆角超过共享8M工作预算");
    --work;
    const auto point = rotate_translate(local, r.position, r.rotation);
    if (points.empty()) first_local = local;
    else if (same(points.back(), point) && !same(previous_local, local))
      throw GeometryPrecisionLimit("矩形坐标计算吞掉非零轮廓边");
    previous_local = local;
    if (points.empty() || !same(points.back(), point)) {
      if (points.size() > max_segments) throw GeometryResourceLimit("矩形轮廓超过曲线分段预算");
      points.push_back(point);
    }
  };
  const double a = r.chamfer_x, b = r.chamfer_y, w = r.width, h = r.height;
  const std::array<Point2D, 4> incoming{{{0, -b}, {w - a, 0}, {w, b - h}, {a, -h}}};
  const std::array<Point2D, 4> outgoing{{{a, 0}, {w, -b}, {w - a, -h}, {0, b - h}}};
  const std::array<Point2D, 4> centers{{{a, -b}, {w - a, -b}, {w - a, b - h}, {a, b - h}}};
  constexpr double start_angles[]{pi, pi / 2, 0, -pi / 2};
  const std::array<Point2D, 4> sharp{{{0, 0}, {w, 0}, {w, -h}, {0, -h}}};
  for (std::size_t i = 0; i < r.corners.size(); ++i) {
    if (r.corners[i] == DisaRectangleCorner::Sharp) { append(sharp[i]); continue; }
    append(incoming[i]);
    if (r.corners[i] == DisaRectangleCorner::Elliptic) {
      // 四分之一椭圆二阶导数界同通用曲线，端点用精确值避免相接处浮点裂缝。
      for (std::size_t j = 1; j < elliptic_segments; ++j) {
        const double angle = start_angles[i] - (pi / 2) * static_cast<double>(j) / elliptic_segments;
        append({centers[i].x + a * std::cos(angle), centers[i].y + b * std::sin(angle)});
      }
    }
    append(outgoing[i]);
  }
  if (!same(previous_local, first_local) && same(points.back(), points.front()))
    throw GeometryPrecisionLimit("矩形坐标计算吞掉非零闭合边");
  if (!same(points.front(), points.back())) {
    if (points.size() > max_segments) throw GeometryResourceLimit("矩形闭合轮廓超过曲线分段预算");
    points.push_back(points.front());
  }
  try { validate_simple_polygon(points, &work); }
  catch (const GeometryResourceLimit&) { throw; }
  catch (const std::runtime_error& e) {
    throw GeometryPrecisionLimit(std::string("矩形计算或量化不能保留二维轮廓: ") + e.what());
  }
  return points;
}
}  // namespace disa_converter::detail
