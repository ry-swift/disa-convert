#include "disa_stroke_face.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <map>

namespace disa_converter::detail {
namespace {
void charge(std::size_t& work, std::size_t count = 1) {
  if (count > work) throw GeometryResourceLimit("Stroke边界并集超过共享工作预算");
  work -= count;
}
long double cross(Point2D a, Point2D b, Point2D p) {
  return (static_cast<long double>(b.x) - a.x) * (p.y - a.y) -
         (static_cast<long double>(b.y) - a.y) * (p.x - a.x);
}
int side(Point2D a, Point2D b, Point2D p) {
  const auto value = cross(a, b, p);
  const auto scale = std::abs((static_cast<long double>(b.x) - a.x) * (p.y - a.y)) +
                     std::abs((static_cast<long double>(b.y) - a.y) * (p.x - a.x));
  const auto coordinates = std::max({1.0, std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y),
                                     std::abs(p.x), std::abs(p.y)});
  const auto error = 64 * std::numeric_limits<double>::epsilon() * scale +
      computed_endpoint_error_bound(coordinates) * std::hypot(b.x - a.x, b.y - a.y);
  return std::abs(value) <= error ? 0 : value > 0 ? 1 : -1;
}
long double area(const std::vector<Point2D>& ring) {
  long double sum = 0;
  for (std::size_t i = 1; i < ring.size(); ++i) sum += cross(ring.front(), ring[i - 1], ring[i]);
  return sum;
}
void simplify_boundary(std::vector<Point2D>& ring, std::size_t& work) {
  const auto redundant = [](Point2D a, Point2D b, Point2D c) {
    return side(a, c, b) == 0 &&
        (static_cast<long double>(b.x - a.x) * (c.x - b.x) +
         static_cast<long double>(b.y - a.y) * (c.y - b.y)) >= 0;
  };
  std::vector<Point2D> result;
  for (std::size_t i = 0; i + 1 < ring.size(); ++i) {
    charge(work);
    while (result.size() > 1 && redundant(result[result.size() - 2], result.back(), ring[i])) {
      charge(work); result.pop_back();
    }
    result.push_back(ring[i]);
  }
  while (result.size() > 2 && redundant(result[result.size() - 2], result.back(), result.front())) {
    charge(work); result.pop_back();
  }
  while (result.size() > 2 && redundant(result.back(), result.front(), result[1])) {
    charge(work, result.size()); result.erase(result.begin());
  }
  result.push_back(result.front());
  ring = std::move(result);
}
struct Edge { std::size_t a, b, owner; std::vector<std::pair<long double, std::size_t>> cuts; };
struct Bounds { double left, right, bottom, top; };
}

DisaFaceGeometry union_stroke_faces(const std::vector<DisaFaceGeometry>& faces,
                                   std::size_t max_segments, std::size_t& work) {
  std::size_t edge_count = 0;
  for (const auto& face : faces) edge_count += face.outline.size() - 1;
  if (edge_count > 1 && edge_count > (2 * work) / (edge_count - 1))
    throw GeometryResourceLimit("Stroke边界交点检查超过共享工作预算");
  std::vector<Point2D> vertices;
  std::map<std::pair<double, double>, std::size_t> points;
  const auto vertex = [&](Point2D p) {
    const auto error = computed_endpoint_error_bound(std::max(std::abs(p.x), std::abs(p.y)));
    for (auto it = points.lower_bound({p.x - error, -std::numeric_limits<double>::infinity()});
         it != points.end() && it->first.first <= p.x + error; ++it) {
      charge(work);
      if (std::hypot(it->first.first - p.x, it->first.second - p.y) <= error) return it->second;
    }
    charge(work);
    if (vertices.size() >= 1024U * 1024U) throw GeometryResourceLimit("Stroke并集顶点超过内存预算");
    const auto id = vertices.size();
    vertices.push_back(p);
    points.emplace(std::make_pair(p.x, p.y), id);
    return id;
  };
  std::vector<Edge> edges;
  std::vector<std::vector<std::size_t>> rings;
  std::vector<Bounds> bounds;
  for (const auto& face : faces) {
    auto ring = face.outline;
    if (area(ring) < 0) std::reverse(ring.begin(), ring.end());
    std::vector<std::size_t> ids;
    Bounds box{ring.front().x, ring.front().x, ring.front().y, ring.front().y};
    for (const auto p : ring) {
      charge(work);
      ids.push_back(vertex(p));
      box.left = std::min(box.left, p.x); box.right = std::max(box.right, p.x);
      box.bottom = std::min(box.bottom, p.y); box.top = std::max(box.top, p.y);
    }
    for (std::size_t i = 1; i < ids.size(); ++i) {
      if (ids[i - 1] == ids[i]) continue;
      if (edges.size() >= 262144U) throw GeometryResourceLimit("Stroke并集边超过内存预算");
      edges.push_back({ids[i - 1], ids[i], rings.size(), {{0, ids[i - 1]}, {1, ids[i]}}});
    }
    rings.push_back(std::move(ids)); bounds.push_back(box);
  }
  std::size_t cuts = edges.size() * 2;
  const auto cut = [&](Edge& edge, long double t, std::size_t id) {
    if (t <= 0 || t >= 1) return;
    charge(work);
    if (++cuts > 2U * 1024U * 1024U) throw GeometryResourceLimit("Stroke并集交点超过内存预算");
    edge.cuts.emplace_back(t, id);
  };
  // 只切真实边界候选，不生成随后会量化坍缩的内部条带。
  for (std::size_t i = 0; i < edges.size(); ++i) for (std::size_t j = 0; j < i; ++j) {
    charge(work);
    auto& a = edges[i]; auto& b = edges[j];
    if (a.owner == b.owner) continue;
    const auto p = vertices[a.a], q = vertices[a.b], r = vertices[b.a], s = vertices[b.b];
    if (std::max(p.x, q.x) < std::min(r.x, s.x) || std::max(r.x, s.x) < std::min(p.x, q.x) ||
        std::max(p.y, q.y) < std::min(r.y, s.y) || std::max(r.y, s.y) < std::min(p.y, q.y)) continue;
    const long double ux = q.x - p.x, uy = q.y - p.y, vx = s.x - r.x, vy = s.y - r.y;
    const auto determinant = ux * vy - uy * vx;
    if (side(p, q, r) == 0 && side(p, q, s) == 0) {
      for (const auto id : {b.a, b.b}) {
        const auto v = vertices[id];
        cut(a, ((v.x - p.x) * ux + (v.y - p.y) * uy) / (ux * ux + uy * uy), id);
      }
      for (const auto id : {a.a, a.b}) {
        const auto v = vertices[id];
        cut(b, ((v.x - r.x) * vx + (v.y - r.y) * vy) / (vx * vx + vy * vy), id);
      }
    } else if (a.a == b.a || a.a == b.b || a.b == b.a || a.b == b.b) {
      continue;
    } else if (determinant != 0) {
      const long double dx = r.x - p.x, dy = r.y - p.y;
      const auto t = (dx * vy - dy * vx) / determinant, u = (dx * uy - dy * ux) / determinant;
      if (t < 0 || t > 1 || u < 0 || u > 1) continue;
      const auto id = vertex({static_cast<double>(p.x + t * ux), static_cast<double>(p.y + t * uy)});
      cut(a, t, id); cut(b, u, id);
    }
  }
  std::map<std::size_t, std::size_t> next;
  for (auto& edge : edges) {
    std::sort(edge.cuts.begin(), edge.cuts.end());
    for (std::size_t i = 1; i < edge.cuts.size(); ++i) {
      const auto start = edge.cuts[i - 1].second, end = edge.cuts[i].second;
      if (start == end) continue;
      const auto a = vertices[start], b = vertices[end];
      const Point2D middle{a.x + (b.x - a.x) / 2, a.y + (b.y - a.y) / 2};
      bool covered = false;
      for (std::size_t owner = 0; owner < rings.size() && !covered; ++owner) {
        charge(work);
        const auto& box = bounds[owner];
        const auto error = computed_endpoint_error_bound(std::max(std::abs(middle.x), std::abs(middle.y)));
        if (owner == edge.owner || middle.x < box.left - error || middle.x > box.right + error ||
            middle.y < box.bottom - error || middle.y > box.top + error) continue;
        bool inside = true, boundary = false, opposite = false;
        const auto& ring = rings[owner];
        for (std::size_t k = 1; k < ring.size(); ++k) {
          charge(work);
          const auto p = vertices[ring[k - 1]], q = vertices[ring[k]];
          const auto sign = side(p, q, middle);
          if (sign < 0) { inside = false; break; }
          if (sign == 0) {
            boundary = true;
            opposite = opposite || (static_cast<long double>(q.x - p.x) * (b.x - a.x) +
                                    static_cast<long double>(q.y - p.y) * (b.y - a.y) < 0);
          }
        }
        covered = inside && (!boundary || opposite || owner < edge.owner);
      }
      if (!covered) {
        const auto [found, inserted] = next.emplace(start, end);
        if (!inserted && found->second != end)
          throw GeometryPrecisionLimit("Stroke并集边界出现相触分支");
      }
    }
  }
  DisaFaceGeometry result;
  result.approximated = true;
  if (next.size() > max_segments) throw GeometryResourceLimit("Stroke并集轮廓超过分段预算");
  while (!next.empty()) {
    const auto start = next.begin()->first;
    auto id = start;
    std::vector<Point2D> ring;
    do {
      charge(work);
      ring.push_back(vertices[id]);
      const auto found = next.find(id);
      if (found == next.end()) throw GeometryPrecisionLimit("Stroke并集边界不闭合");
      id = found->second;
      next.erase(found);
    } while (id != start);
    ring.push_back(ring.front());
    simplify_boundary(ring, work);
    const auto signed_area = area(ring);
    if (signed_area > 0) {
      if (!result.outline.empty()) throw GeometryPrecisionLimit("连续Stroke的距离集出现多个外轮廓");
      result.outline = std::move(ring);
    } else if (signed_area < 0) result.holes.push_back(std::move(ring));
    else throw GeometryPrecisionLimit("Stroke并集轮廓面积退化");
  }
  return result;
}
}
