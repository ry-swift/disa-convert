#include "disa_font_boolean.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
namespace {
struct Edge { Point2D a, b; std::size_t owner; };
void charge(std::size_t& work) {
  if (!work) throw GeometryResourceLimit("字形布尔运算超过共享8M工作预算");
  --work;
}
long double cross(long double x, long double y, long double u, long double v) { return x * v - y * u; }
double ordinate(const Edge& edge, double x) {
  if (x == edge.a.x) return edge.a.y;
  if (x == edge.b.x) return edge.b.y;
  return static_cast<double>(edge.a.y + (static_cast<long double>(x) - edge.a.x) *
      (edge.b.y - edge.a.y) / (edge.b.x - edge.a.x));
}
}

std::vector<std::vector<Point2D>> font_face_boolean(std::span<const DisaFaceGeometry> faces,
    const std::optional<std::array<double, 4>>& rectangle, std::size_t max_segments, std::size_t& work,
    std::optional<std::size_t> intersection_begin) {
  if (intersection_begin && (rectangle || *intersection_begin == 0 || *intersection_begin >= faces.size()))
    throw std::logic_error("面布尔交集的分组边界非法");
  std::vector<Edge> edges;
  std::vector<double> cuts;
  const auto add = [&](const std::vector<Point2D>& ring, std::size_t owner) {
    for (std::size_t i = 1; i < ring.size(); ++i) {
      charge(work);
      edges.push_back({ring[i - 1], ring[i], owner});
      cuts.push_back(ring[i - 1].x);
    }
  };
  for (std::size_t i = 0; i < faces.size(); ++i) {
    add(faces[i].outline, i);
    for (const auto& hole : faces[i].holes) add(hole, i);
  }
  if (rectangle) {
    const auto& r = *rectangle;
    if (!std::all_of(r.begin(), r.end(), [](double n) { return std::isfinite(n); }) || r[0] >= r[2] || r[1] >= r[3])
      throw std::runtime_error("反相扩展后矩形必须保持有限正尺寸");
    add({{r[0], r[1]}, {r[2], r[1]}, {r[2], r[3]}, {r[0], r[3]}, {r[0], r[1]}}, faces.size());
  }
  for (std::size_t i = 0; i < edges.size(); ++i) for (std::size_t j = 0; j < i; ++j) {
    charge(work);
    const auto& a = edges[i]; const auto& b = edges[j];
    if (std::max(a.a.x, a.b.x) < std::min(b.a.x, b.b.x) || std::max(b.a.x, b.b.x) < std::min(a.a.x, a.b.x) ||
        std::max(a.a.y, a.b.y) < std::min(b.a.y, b.b.y) || std::max(b.a.y, b.b.y) < std::min(a.a.y, a.b.y)) continue;
    const long double ux = a.b.x - a.a.x, uy = a.b.y - a.a.y;
    const long double vx = b.b.x - b.a.x, vy = b.b.y - b.a.y;
    const long double dx = b.a.x - a.a.x, dy = b.a.y - a.a.y;
    const auto determinant = cross(ux, uy, vx, vy);
    if (!determinant) continue;
    const auto t = cross(dx, dy, vx, vy) / determinant, u = cross(dx, dy, ux, uy) / determinant;
    if (t > 0 && t < 1 && u > 0 && u < 1) cuts.push_back(static_cast<double>(a.a.x + t * ux));
  }
  std::sort(cuts.begin(), cuts.end());
  std::vector<double> unique;
  for (const auto x : cuts) {
    if (!unique.empty() && std::abs(x - unique.back()) <= 64 * std::numeric_limits<double>::epsilon() *
        std::max({1.0, std::abs(x), std::abs(unique.back())})) continue;
    if (!unique.empty() && quantize_s_expr_decimal(x) == quantize_s_expr_decimal(unique.back()))
      throw GeometryPrecisionLimit("字形布尔交点间距小于目标精度");
    unique.push_back(x);
  }
  std::vector<std::vector<Point2D>> result;
  for (std::size_t c = 1; c < unique.size(); ++c) {
    const auto left = unique[c - 1], right = unique[c], middle = left + (right - left) / 2;
    std::vector<const Edge*> crossings;
    for (const auto& edge : edges) {
      charge(work);
      if (std::min(edge.a.x, edge.b.x) < middle && middle < std::max(edge.a.x, edge.b.x)) crossings.push_back(&edge);
    }
    std::sort(crossings.begin(), crossings.end(), [&](const auto* a, const auto* b) { return ordinate(*a, middle) < ordinate(*b, middle); });
    std::vector<bool> inside(faces.size() + 1);
    std::size_t glyph_count = 0, intersection_count = 0;
    for (std::size_t i = 0; i + 1 < crossings.size(); ++i) {
      charge(work);
      const auto owner = crossings[i]->owner;
      inside[owner] = !inside[owner];
      if (owner < faces.size()) {
        auto& count = intersection_begin && owner >= *intersection_begin ? intersection_count : glyph_count;
        if (inside[owner]) ++count; else --count;
      }
      // 先合并全部FontShape，再与矩形异或；负扩展仍保留矩形外的字形部分。
      const bool filled = intersection_begin ? glyph_count != 0 && intersection_count != 0 :
          (glyph_count != 0) != (rectangle && inside.back());
      if (!filled ||
          ordinate(*crossings[i], middle) == ordinate(*crossings[i + 1], middle)) continue;
      std::vector<Point2D> ring;
      for (const auto point : {Point2D{left, ordinate(*crossings[i], left)}, Point2D{right, ordinate(*crossings[i], right)},
                              Point2D{right, ordinate(*crossings[i + 1], right)}, Point2D{left, ordinate(*crossings[i + 1], left)}}) {
        const Point2D rounded{quantize_s_expr_decimal(point.x), quantize_s_expr_decimal(point.y)};
        if (ring.empty() || ring.back().x != rounded.x || ring.back().y != rounded.y) ring.push_back(rounded);
      }
      if (ring.size() > 1 && ring.front().x == ring.back().x && ring.front().y == ring.back().y) ring.pop_back();
      if (ring.size() < 3) throw GeometryPrecisionLimit("字形布尔分片在目标精度下退化");
      ring.push_back(ring.front());
      validate_simple_polygon(ring, &work);
      if (result.size() == max_segments) throw GeometryResourceLimit("字形布尔分片超过分段预算");
      result.push_back(std::move(ring));
    }
  }
  // 相邻片的长边在旋转量化前统一插入T形交点，否则局部短边会与整条长边形成细裂缝。
  std::vector<Point2D> vertices;
  for (const auto& ring : result) for (std::size_t i = 0; i + 1 < ring.size(); ++i) vertices.push_back(ring[i]);
  for (auto& ring : result) {
    std::vector<Point2D> split;
    for (std::size_t i = 1; i < ring.size(); ++i) {
      const auto a = ring[i - 1], b = ring[i];
      std::vector<std::pair<long double, Point2D>> cuts{{0, a}};
      const long double dx = b.x - a.x, dy = b.y - a.y;
      for (const auto p : vertices) {
        charge(work);
        const long double px = p.x - a.x, py = p.y - a.y;
        const auto t = (px * dx + py * dy) / (dx * dx + dy * dy);
        const auto error = 64 * std::numeric_limits<double>::epsilon() * (std::abs(px * dy) + std::abs(py * dx));
        if (t > 0 && t < 1 && std::abs(cross(px, py, dx, dy)) <= error) cuts.emplace_back(t, p);
      }
      std::sort(cuts.begin(), cuts.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
      for (const auto& [t, p] : cuts)
        if (split.empty() || split.back().x != p.x || split.back().y != p.y) split.push_back(p);
    }
    if (split.size() > max_segments) throw GeometryResourceLimit("字形共享边细分超过分段预算");
    split.push_back(split.front());
    ring = std::move(split);
  }
  return result;
}
}
