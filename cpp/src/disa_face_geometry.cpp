#include "disa_face_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_curve_closure.hpp"
#include "disa_symbol_ellipse.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_ring_edge_index.hpp"
#include "disa_stroke_face.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>

namespace disa_converter::detail {
namespace {
constexpr double pi = 3.14159265358979323846;
bool same(Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; }
void consume(std::size_t& work, std::size_t amount = 1) {
  if (amount > work) throw GeometryResourceLimit("二维面投影超过共享8M工作预算");
  work -= amount;
}
Point2D rounded(Point2D p) {
  return {quantize_s_expr_decimal(p.x), quantize_s_expr_decimal(p.y)};
}
void close_ring(std::vector<Point2D>& points, std::size_t max_segments) {
  if (points.empty()) throw std::runtime_error("二维面边界为空");
  if (!same(points.front(), points.back())) points.push_back(points.front());
  if (points.size() - 1 > max_segments) throw GeometryResourceLimit("二维面闭合边界超过分段预算");
}
std::vector<Point2D> sample_loop(const std::string& ref, const DisaFootprintRecordSet& records,
    const DisaSymbolMaps& maps, std::size_t max_segments, std::size_t& work, bool& approximated,
    bool& seams_normalized,
    bool explicit_closed = false) {
  consume(work);
  std::vector<Point2D> points;
  if (const auto found = maps.circles.find(ref); found != maps.circles.end()) {
    const auto& circle = *found->second;
    points = sample_arc(circle.center, circle.radius, 0, 2 * pi, max_segments);
    points.back() = points.front();
    approximated = true;
  } else if (const auto found = maps.rectangles.find(ref); found != maps.rectangles.end()) {
    const auto& rectangle = *found->second;
    points = rectangle_outline(rectangle, max_segments, &work);
    if (rectangle_has_chamfer(rectangle) &&
        std::find(rectangle.corners.begin(), rectangle.corners.end(), DisaRectangleCorner::Elliptic) != rectangle.corners.end())
      approximated = true;
  } else if (const auto found = maps.ngons.find(ref); found != maps.ngons.end()) {
    points = ngon_points(*found->second, max_segments);
  } else if (const auto found = maps.ellipses.find(ref); found != maps.ellipses.end()) {
    std::vector<DisaDiagnostic> errors;
    const auto graphic = ellipse_graphic(*found->second, &errors, "$.Face2D." + ref, max_segments);
    if (!graphic) {
      const auto message = errors.empty() ? "二维面椭圆投影失败" : errors.front().message;
      if (!errors.empty() && errors.front().code == "RESOURCE_LIMIT_EXCEEDED") throw GeometryResourceLimit(message);
      if (!errors.empty() && (errors.front().code == "SYMBOL_ELLIPSE_PRECISION_LIMIT" ||
          errors.front().code == "TARGET_PRECISION_LIMIT")) throw GeometryPrecisionLimit(message);
      throw std::runtime_error(message);
    }
    points = graphic->kind == "circle" ? sample_arc(*graphic->center, *graphic->radius, 0, 2 * pi, max_segments)
                                        : graphic->points;
    points.back() = points.front();
    approximated = true;
  } else if (const auto stroke = std::find_if(records.strokes.begin(), records.strokes.end(),
                 [&](const auto& item) { return item.id == ref; }); stroke != records.strokes.end()) {
    const auto line = maps.line_segments.find(stroke->curve);
    if (line == maps.line_segments.end()) throw GeometryUnsupported("此Stroke曲线的偏移面尚无等价证明");
    if (!std::isfinite(stroke->width) || stroke->width <= 0) throw std::runtime_error("Stroke宽度必须为正有限值");
    const auto a = line->second->start, b = line->second->end;
    const auto angle = std::atan2(b.y - a.y, b.x - a.x), radius = stroke->width / 2;
    if (same(a, b)) {
      points = sample_arc(a, radius, 0, 2 * pi, max_segments);
      points.back() = points.front();
    } else {
      points = sample_arc(b, radius, angle - pi / 2, angle + pi / 2, max_segments);
      const auto end_cap = sample_arc(a, radius, angle + pi / 2, angle + 3 * pi / 2, max_segments);
      if (points.size() + end_cap.size() > max_segments + 1)
        throw GeometryResourceLimit("Stroke胶囊超过曲线分段预算");
      points.insert(points.end(), end_cap.begin(), end_cap.end());
    }
    approximated = true;
  } else {
    points = sample_symbol_curve(ref, maps, max_segments, 0, &work, explicit_closed ? &seams_normalized : nullptr);
    std::size_t check_work = work;
    approximated = approximated || !is_linear_symbol_curve(ref, maps, check_work);
    work = check_work;
  }
  if (explicit_closed) {
    const auto closure = normalize_curve_closure(points, ref, maps, work, CurveClosurePolicy::AutoCloseFace);
    seams_normalized = seams_normalized || closure.normalized;
  }
  close_ring(points, max_segments);
  return points;
}
long double cross(Point2D a, Point2D b, Point2D c) {
  return (static_cast<long double>(b.x) - a.x) * (static_cast<long double>(c.y) - a.y) -
      (static_cast<long double>(b.y) - a.y) * (static_cast<long double>(c.x) - a.x);
}
int side(Point2D a, Point2D b, Point2D p) {
  const auto value = cross(a, b, p);
  const auto scale = std::abs((static_cast<long double>(b.x) - a.x) * (p.y - a.y)) +
      std::abs((static_cast<long double>(b.y) - a.y) * (p.x - a.x));
  return std::abs(value) <= 64 * std::numeric_limits<double>::epsilon() * scale ? 0 : value > 0 ? 1 : -1;
}
bool touches(Point2D a, Point2D b, Point2D c, Point2D d) {
  if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
      std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y)) return false;
  return side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0;
}
bool inside(Point2D p, const std::vector<Point2D>& ring, std::size_t& work) {
  bool result = false;
  for (std::size_t i = 1; i < ring.size(); ++i) {
    consume(work);
    const auto a = ring[i - 1], b = ring[i];
    if ((a.y > p.y) != (b.y > p.y) &&
        static_cast<long double>(p.x) < a.x + (static_cast<long double>(p.y) - a.y) * (b.x - a.x) / (b.y - a.y))
      result = !result;
  }
  return result;
}
void separate(const std::vector<Point2D>& a, const std::vector<Point2D>& b, std::size_t& work,
              bool point_contacts = false) {
  DisaRingEdgeIndex index(b, work);
  for (std::size_t i = 1; i < a.size(); ++i) {
    consume(work);
    index.overlapping(a[i - 1], a[i], [&](Point2D first, Point2D second) {
      if (!touches(a[i - 1], a[i], first, second)) return;
      if (point_contacts) {
        for (const auto p : {a[i - 1], a[i]}) for (const auto q : {first, second}) {
          if (!same(p, q)) continue;
          const auto u = same(p, a[i - 1]) ? a[i] : a[i - 1];
          const auto v = same(q, first) ? second : first;
          if (side(p, u, v) != 0 ||
              (static_cast<long double>(u.x - p.x) * (v.x - p.x) +
               static_cast<long double>(u.y - p.y) * (v.y - p.y)) <= 0) return;
        }
      }
      throw std::runtime_error("二维面内外环相交或接触");
    });
  }
}
void validate_relations(const DisaFaceGeometry& face, std::size_t& work) {
  std::vector<std::pair<Point2D, Point2D>> bounds;
  for (const auto& ring : face.holes) {
    Point2D low = ring.front(), high = ring.front();
    for (const auto p : ring) {
      consume(work);
      low = {std::min(low.x, p.x), std::min(low.y, p.y)};
      high = {std::max(high.x, p.x), std::max(high.y, p.y)};
    }
    bounds.emplace_back(low, high);
  }
  for (std::size_t i = 0; i < face.holes.size(); ++i) {
    const auto& hole = face.holes[i];
    separate(face.outline, hole, work, face.point_contacts);
    if (!inside(hole.front(), face.outline, work)) throw std::runtime_error("二维面内洞必须完全位于外轮廓内");
    for (std::size_t j = 0; j < i; ++j) {
      consume(work);
      const auto& [a, b] = bounds[i];
      const auto& [c, d] = bounds[j];
      if (b.x < c.x || d.x < a.x || b.y < c.y || d.y < a.y) continue;
      separate(hole, face.holes[j], work);
      if (inside(hole.front(), face.holes[j], work) || inside(face.holes[j].front(), hole, work))
        throw std::runtime_error("二维面内洞不能重叠或嵌套");
    }
  }
}
long double area(const std::vector<Point2D>& ring) {
  long double result = 0;
  for (std::size_t i = 1; i < ring.size(); ++i) result += cross(ring.front(), ring[i - 1], ring[i]);
  return std::abs(result) / 2;
}
std::uint64_t grid_area(const std::vector<Point2D>& ring, std::size_t& work) {
  const auto coordinate = [](double value) {
    const auto scaled = std::round(static_cast<long double>(quantize_s_expr_decimal(value)) * kSExprDecimalScale);
    const auto bound = std::ldexp(1.0L, std::numeric_limits<std::int64_t>::digits);
    if (scaled <= -bound || scaled >= bound)
      throw GeometryPrecisionLimit("面分解坐标超过精确整数核对范围");
    return static_cast<std::int64_t>(scaled);
  };
  const auto subtract = [](std::int64_t a, std::int64_t b) {
    if ((b > 0 && a < std::numeric_limits<std::int64_t>::min() + b) ||
        (b < 0 && a > std::numeric_limits<std::int64_t>::max() + b))
      throw GeometryPrecisionLimit("面分解跨度超过精确整数面积核对范围");
    return a - b;
  };
  const auto add = [](std::int64_t a, std::int64_t b) {
    if ((b > 0 && a > std::numeric_limits<std::int64_t>::max() - b) ||
        (b < 0 && a < std::numeric_limits<std::int64_t>::min() - b))
      throw GeometryPrecisionLimit("面分解的量化面积超过精确整数核对范围");
    return a + b;
  };
  const auto ox = coordinate(ring.front().x), oy = coordinate(ring.front().y);
  std::int64_t sum = 0;
  for (std::size_t i = 1; i < ring.size(); ++i) {
    consume(work);
    const auto ax = subtract(coordinate(ring[i - 1].x), ox), ay = subtract(coordinate(ring[i - 1].y), oy);
    const auto bx = subtract(coordinate(ring[i].x), ox), by = subtract(coordinate(ring[i].y), oy);
    // 平移到首点避免绝对坐标放大；整数溢出时不能用相对面积容差掩盖丢孔。
    constexpr std::int64_t product_limit = 3037000499LL;
    const auto outside = [](std::int64_t n) { return n < -product_limit || n > product_limit; };
    if (outside(ax) || outside(ay) || outside(bx) || outside(by))
      throw GeometryPrecisionLimit("面分解跨度超过精确整数面积核对范围");
    sum = add(sum, add(ax * by, -(ay * bx)));
  }
  return sum < 0 ? static_cast<std::uint64_t>(-(sum + 1)) + 1 : static_cast<std::uint64_t>(sum);
}
}  // namespace

DisaFaceGeometry sample_disa_face(const std::string& ref, const DisaFootprintRecordSet& records,
    const DisaSymbolMaps& maps, std::size_t max_segments, std::size_t& work) {
  validate_geometry_segments(max_segments);
  DisaFaceGeometry face;
  const auto stroke = std::find_if(records.strokes.begin(), records.strokes.end(), [&](const auto& item) { return item.id == ref; });
  if (stroke != records.strokes.end() && maps.line_segments.find(stroke->curve) == maps.line_segments.end()) {
    if (const auto arc = maps.arcs.find(stroke->curve); arc != maps.arcs.end()) {
      face = arc_stroke_face(*arc->second, stroke->width, max_segments);
    } else face = general_stroke_face(*stroke, maps, max_segments, work);
    validate_disa_face(face, work);
    return face;
  }
  if (const auto polygon = std::find_if(records.polygons.begin(), records.polygons.end(),
          [&](const auto& item) { return item.id == ref; }); polygon != records.polygons.end()) {
    face.outline = sample_loop(polygon->outline, records, maps, max_segments, work, face.approximated, face.seams_normalized, true);
    std::size_t segments = face.outline.size() - 1;
    for (const auto& hole : polygon->holes) {
      if (segments >= max_segments) throw GeometryResourceLimit("二维面内外环耗尽分段预算");
      auto ring = sample_loop(hole, records, maps, max_segments - segments, work, face.approximated, face.seams_normalized, true);
      segments += ring.size() - 1;
      face.holes.push_back(std::move(ring));
    }
  } else if (const auto donut = std::find_if(records.donuts.begin(), records.donuts.end(),
                 [&](const auto& item) { return item.id == ref; }); donut != records.donuts.end()) {
    if (!(donut->inner_radius > 0 && donut->outer_radius > donut->inner_radius))
      throw std::runtime_error("Donut必须满足0<内半径<外半径");
    face.outline = sample_arc(donut->center, donut->outer_radius, 0, 2 * pi, max_segments);
    face.outline.back() = face.outline.front();
    const auto used = face.outline.size() - 1;
    if (used >= max_segments) throw GeometryResourceLimit("Donut内外环耗尽分段预算");
    auto hole = sample_arc(donut->center, donut->inner_radius, 0, 2 * pi, max_segments - used);
    hole.back() = hole.front();
    face.holes.push_back(std::move(hole));
    face.approximated = true;
  } else {
    face.outline = sample_loop(ref, records, maps, max_segments, work, face.approximated, face.seams_normalized);
  }
  validate_disa_face(face, work);
  return face;
}

void validate_disa_face(const DisaFaceGeometry& face, std::size_t& work) {
  validate_simple_polygon(face.outline, &work);
  for (const auto& hole : face.holes) validate_simple_polygon(hole, &work);
  validate_relations(face, work);
  consume(work, face.outline.size());
  for (const auto& hole : face.holes) consume(work, hole.size());
  auto target = face;
  bool changed = false;
  const auto quantize = [&](Point2D& p) { const auto q = rounded(p); changed = changed || !same(p, q); p = q; };
  for (auto& p : target.outline) quantize(p);
  for (auto& hole : target.holes) for (auto& p : hole) quantize(p);
  if (!changed) return;
  try { validate_relations(target, work); }
  catch (const GeometryResourceLimit&) { throw; }
  catch (const std::runtime_error& error) {
    throw GeometryPrecisionLimit(std::string("六位小数舍入改变二维面孔洞拓扑: ") + error.what());
  }
}

std::vector<std::vector<Point2D>> decompose_disa_face(const DisaFaceGeometry& face,
    std::size_t max_segments, std::size_t& work) {
  if (face.holes.empty()) return {face.outline};
  struct Edge { Point2D a, b; std::size_t ring; std::vector<Point2D> cuts; };
  std::vector<Edge> edges;
  std::vector<double> xs;
  const auto add_ring = [&](const std::vector<Point2D>& ring, std::size_t index) {
    for (std::size_t i = 1; i < ring.size(); ++i) {
      consume(work);
      edges.push_back({ring[i - 1], ring[i], index, {ring[i - 1]}});
      xs.push_back(ring[i - 1].x);
    }
  };
  add_ring(face.outline, 0);
  for (std::size_t i = 0; i < face.holes.size(); ++i) add_ring(face.holes[i], i + 1);
  std::sort(xs.begin(), xs.end(), [&](double a, double b) { consume(work); return a < b; });
  xs.erase(std::unique(xs.begin(), xs.end(), [&](double a, double b) { consume(work); return a == b; }), xs.end());
  std::vector<std::size_t> starts, active;
  for (std::size_t i = 0; i < edges.size(); ++i) {
    consume(work);
    if (edges[i].a.x != edges[i].b.x) starts.push_back(i);
  }
  std::sort(starts.begin(), starts.end(), [&](std::size_t a, std::size_t b) {
    consume(work);
    const auto x = std::min(edges[a].a.x, edges[a].b.x), y = std::min(edges[b].a.x, edges[b].b.x);
    return x != y ? x < y : a < b;
  });
  std::size_t next_edge = 0;
  const auto ordinate = [](const Edge& edge, double x) {
    return edge.a.y + (static_cast<long double>(x) - edge.a.x) *
        (edge.b.y - edge.a.y) / (edge.b.x - edge.a.x);
  };
  const auto at = [](const Edge& edge, double x) {
    return Point2D{x, static_cast<double>(edge.a.y + (static_cast<long double>(x) - edge.a.x) *
                                          (edge.b.y - edge.a.y) / (edge.b.x - edge.a.x))};
  };
  std::vector<std::vector<Point2D>> pieces;
  std::size_t output_segments = 0;
  struct Strip { std::size_t low, high; double left, right; };
  std::vector<Strip> strips;
  using Pair = std::pair<std::size_t, std::size_t>;
  const auto pair_order = [&](const Pair& a, const Pair& b) { consume(work); return a < b; };
  std::map<Pair, std::size_t, decltype(pair_order)> last_strip(pair_order);
  for (std::size_t column = 1; column < xs.size(); ++column) {
    consume(work);
    const auto left = xs[column - 1], right = xs[column];
    while (next_edge < starts.size() && std::min(edges[starts[next_edge]].a.x, edges[starts[next_edge]].b.x) <= left) {
      consume(work);
      active.push_back(starts[next_edge++]);
    }
    active.erase(std::remove_if(active.begin(), active.end(), [&](std::size_t index) {
      consume(work);
      return std::max(edges[index].a.x, edges[index].b.x) <= left;
    }), active.end());
    std::vector<std::pair<long double, std::size_t>> crossings;
    // 仅扫描跨过当前条带的活动边；不再为每列重复遍历所有远处边。
    for (const auto i : active) {
      consume(work);
      const auto& edge = edges[i];
      if (edge.a.x != edge.b.x && left >= std::min(edge.a.x, edge.b.x) &&
          right <= std::max(edge.a.x, edge.b.x))
        crossings.emplace_back((ordinate(edge, left) + ordinate(edge, right)) / 2, i);
    }
    std::sort(crossings.begin(), crossings.end(), [&](const auto& a, const auto& b) {
      consume(work);
      return a < b;
    });
    if (crossings.size() % 2) throw std::runtime_error("二维面条带交点不能形成闭合覆盖");
    for (std::size_t i = 0; i < crossings.size(); i += 2) {
      consume(work);
      const Pair pair{crossings[i].second, crossings[i + 1].second};
      const auto previous = last_strip.find(pair);
      // 上下两条源边不变时，跨列延长同一梯形，不制造无意义的内部切线。
      if (previous != last_strip.end() && strips[previous->second].right == left)
        strips[previous->second].right = right;
      else {
        last_strip.insert_or_assign(pair, strips.size());
        strips.push_back({pair.first, pair.second, left, right});
      }
    }
  }
  for (const auto& strip : strips) {
    consume(work);
    auto& low = edges[strip.low];
    auto& high = edges[strip.high];
    const auto a = at(low, strip.left), b = at(low, strip.right),
               c = at(high, strip.right), d = at(high, strip.left);
    low.cuts.insert(low.cuts.end(), {a, b});
    high.cuts.insert(high.cuts.end(), {c, d});
    std::vector<Point2D> piece;
    for (const auto p : {a, b, c, d}) {
      const auto point = rounded(p);
      if (piece.empty() || !same(piece.back(), point)) piece.push_back(point);
    }
    if (piece.size() > 1 && same(piece.front(), piece.back())) piece.pop_back();
    if (piece.size() < 3) continue;
    piece.push_back(piece.front());
    if (area(piece) == 0) continue;
    try { validate_simple_polygon(piece, &work); }
    catch (const GeometryResourceLimit&) { throw; }
    catch (const std::runtime_error& error) {
      throw GeometryPrecisionLimit(std::string("分片量化后不能保留简单边界: ") + error.what());
    }
    output_segments += piece.size() - 1;
    if (output_segments > max_segments) throw GeometryResourceLimit("二维面分解产物超过分段预算");
    pieces.push_back(std::move(piece));
  }
  DisaFaceGeometry split;
  split.point_contacts = face.point_contacts;
  split.holes.resize(face.holes.size());
  for (auto& edge : edges) {
    edge.cuts.push_back(edge.b);
    std::sort(edge.cuts.begin(), edge.cuts.end(), [&](Point2D a, Point2D b) {
      consume(work);
      if (edge.a.x != edge.b.x) return edge.a.x < edge.b.x ? a.x < b.x : a.x > b.x;
      return edge.a.y < edge.b.y ? a.y < b.y : a.y > b.y;
    });
    auto& ring = edge.ring == 0 ? split.outline : split.holes[edge.ring - 1];
    for (const auto p : edge.cuts) {
      consume(work);
      const auto point = rounded(p);
      if (ring.empty() || !same(ring.back(), point)) ring.push_back(point);
    }
  }
  try { validate_disa_face(split, work); }
  catch (const GeometryResourceLimit&) { throw; }
  catch (const std::runtime_error& error) {
    throw GeometryPrecisionLimit(std::string("分片交点量化改变面拓扑: ") + error.what());
  }
  auto expected = grid_area(split.outline, work);
  for (const auto& hole : split.holes) {
    const auto hole_area = grid_area(hole, work);
    if (hole_area >= expected) throw GeometryPrecisionLimit("面分解内洞面积不能吞没外环");
    expected -= hole_area;
  }
  std::uint64_t actual = 0;
  for (const auto& piece : pieces) {
    const auto piece_area = grid_area(piece, work);
    if (piece_area > std::numeric_limits<std::uint64_t>::max() - actual)
      throw GeometryPrecisionLimit("面分解的累计量化面积超过精确整数范围");
    actual += piece_area;
  }
  if (pieces.empty() || actual != expected)
    throw GeometryPrecisionLimit("二维面分解不能保留量化后外环减内洞的完整面积");
  return pieces;
}
}  // namespace disa_converter::detail
