#include "footprint_thermal_geometry.hpp"

#include "disa_face_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_ring_edge_index.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
namespace {
constexpr double chord_error = 0.000229, seam_error = 0.0001;
bool same(Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; }
void consume(std::size_t& work, std::size_t amount = 1) {
  if (amount > work) throw GeometryResourceLimit("热焊轮廓超过共享8M工作预算");
  work -= amount;
}
struct Segment {
  std::vector<Point2D> points;
  bool computed = false;
};
std::optional<Point2D> connection(Point2D a, bool computed_a, Point2D b, bool computed_b) {
  if (same(a, b)) return a;
  if (!computed_a && !computed_b) return std::nullopt;
  const Point2D anchor = !computed_a ? a : !computed_b ? b : Point2D{a.x / 2 + b.x / 2, a.y / 2 + b.y / 2};
  if ((computed_a && std::hypot(anchor.x - a.x, anchor.y - a.y) > seam_error) ||
      (computed_b && std::hypot(anchor.x - b.x, anchor.y - b.y) > seam_error)) return std::nullopt;
  return anchor;
}
Point2D endpoint(const Segment& segment, int reversed, bool first) {
  return first != (reversed != 0) ? segment.points.front() : segment.points.back();
}
void flatten(const std::string& reference, const DisaSymbolMaps& maps, std::vector<Segment>& segments,
             std::size_t limit, std::size_t& used, std::size_t& work, std::size_t depth = 0) {
  consume(work);
  if (depth > 64) throw GeometryResourceLimit("热焊轮廓曲线嵌套超过64层");
  if (const auto curve = maps.polycurves.find(reference); curve != maps.polycurves.end()) {
    for (const auto& child : curve->second->curves) flatten(child, maps, segments, limit, used, work, depth + 1);
    return;
  }
  Segment segment;
  if (const auto line = maps.line_segments.find(reference); line != maps.line_segments.end()) {
    segment.points = {line->second->start, line->second->end};
  } else if (const auto found = maps.arcs.find(reference); found != maps.arcs.end()) {
    const auto& arc = *found->second;
    const auto angles = normalize_arc_angles(arc.start_angle, arc.end_angle, arc.radius, arc.center);
    // 弦误差外预留0.0001mm接点修正、0.00002mm浮点界及六位量化，总计小于0.00035mm。
    const auto needed = std::max(angles.full_circle ? 4.0 : 2.0,
        std::ceil(std::abs(angles.sweep) * std::sqrt(arc.radius / (8 * chord_error))));
    if (!std::isfinite(needed) || needed > static_cast<double>(limit - used))
      throw GeometryResourceLimit("热焊圆弧超过曲线分段预算");
    const auto count = static_cast<std::size_t>(needed);
    consume(work, count + 1);
    segment.points.reserve(count + 1);
    for (std::size_t i = 0; i <= count; ++i)
      segment.points.push_back(circle_point(arc.center, arc.radius, angles.start + angles.sweep * i / count));
    if (angles.full_circle) segment.points.back() = segment.points.front();
    segment.computed = true;
  } else throw GeometryUnsupported("热焊复合曲线只支持直线与圆弧");
  if (segment.points.size() - 1 > limit - used) throw GeometryResourceLimit("热焊轮廓超过曲线分段预算");
  used += segment.points.size() - 1;
  validate_target_polyline(segment.points);
  segments.push_back(std::move(segment));
}
std::vector<Point2D> assemble(const std::vector<Segment>& segments, const std::vector<int>& directions,
                            std::size_t& work) {
  std::vector<std::vector<Point2D>> oriented;
  for (std::size_t i = 0; i < segments.size(); ++i) {
    consume(work, segments[i].points.size());
    oriented.push_back(segments[i].points);
    if (directions[i]) std::reverse(oriented.back().begin(), oriented.back().end());
  }
  for (std::size_t i = 0; i < segments.size(); ++i) {
    const auto next = (i + 1) % segments.size();
    const auto anchor = connection(oriented[i].back(), segments[i].computed,
                                   oriented[next].front(), segments[next].computed);
    if (!anchor) throw GeometryUnsupported("热焊轮廓接点无法在约定误差内连接");
    oriented[i].back() = *anchor;
    oriented[next].front() = *anchor;
  }
  std::vector<Point2D> ring;
  for (const auto& segment : oriented) {
    if (ring.empty()) ring.push_back(segment.front());
    ring.insert(ring.end(), segment.begin() + 1, segment.end());
  }
  return ring;
}
bool equivalent_ring(const std::vector<Point2D>& a, const std::vector<Point2D>& b, std::size_t& work) {
  if (a.size() != b.size()) return false;
  const auto count = a.size() - 1;
  const auto minimum = [&](const auto& ring) {
    std::size_t index = 0;
    for (std::size_t i = 1; i < count; ++i) {
      consume(work);
      if (ring[i].x < ring[index].x || (ring[i].x == ring[index].x && ring[i].y < ring[index].y)) index = i;
    }
    return index;
  };
  const auto first = minimum(a), second = minimum(b);
  bool forward = true, reverse = true;
  for (std::size_t i = 0; i < count; ++i) {
    consume(work);
    forward = forward && same(a[(first + i) % count], b[(second + i) % count]);
    reverse = reverse && same(a[(first + i) % count], b[(second + count - i) % count]);
  }
  return forward || reverse;
}
std::vector<Point2D> connect_ring(const std::vector<Segment>& segments, std::size_t& work) {
  if (segments.empty()) throw GeometryUnsupported("热焊轮廓没有有效曲线");
  std::vector<Point2D> result;
  // 每段只有正反两个状态；动态规划计数到2即止，避免畸形短段触发指数搜索。
  for (int first = 0; first != 2; ++first) {
    std::vector<std::array<int, 2>> counts(segments.size(), {0, 0}), previous(segments.size(), {-1, -1});
    counts.front()[first] = 1;
    for (std::size_t i = 1; i < segments.size(); ++i) for (int current = 0; current != 2; ++current)
      for (int before = 0; before != 2; ++before) {
        consume(work);
        if (!counts[i - 1][before] || !connection(endpoint(segments[i - 1], before, false), segments[i - 1].computed,
                                                  endpoint(segments[i], current, true), segments[i].computed)) continue;
        counts[i][current] = std::min(2, counts[i][current] + counts[i - 1][before]);
        previous[i][current] = before;
      }
    for (int last = 0; last != 2; ++last) {
      if (!counts.back()[last] || !connection(endpoint(segments.back(), last, false), segments.back().computed,
                                               endpoint(segments.front(), first, true), segments.front().computed)) continue;
      if (counts.back()[last] != 1) throw GeometryUnsupported("热焊轮廓端点连接方向不唯一");
      std::vector<int> directions(segments.size());
      directions.back() = last;
      for (std::size_t i = segments.size() - 1; i > 0; --i) directions[i - 1] = previous[i][directions[i]];
      auto ring = assemble(segments, directions, work);
      if (!result.empty() && !equivalent_ring(result, ring, work))
        throw GeometryUnsupported("热焊轮廓存在不同的闭环解");
      result = std::move(ring);
    }
  }
  if (result.empty()) throw GeometryUnsupported("热焊轮廓存在真实直线断口或超过0.0001mm的圆弧接点偏差");
  return result;
}
int side(Point2D a, Point2D b, Point2D p) {
  const long double x = static_cast<long double>(b.x) - a.x, y = static_cast<long double>(b.y) - a.y;
  const long double px = static_cast<long double>(p.x) - a.x, py = static_cast<long double>(p.y) - a.y;
  const auto value = x * py - y * px;
  const auto uncertainty = 64 * std::numeric_limits<double>::epsilon() * (std::abs(x * py) + std::abs(y * px));
  return std::abs(value) <= uncertainty ? 0 : value > 0 ? 1 : -1;
}
bool intersects(Point2D a, Point2D b, Point2D c, Point2D d) {
  if (std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
      std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y)) return false;
  return side(a, b, c) * side(a, b, d) <= 0 && side(c, d, a) * side(c, d, b) <= 0;
}
bool inside(Point2D p, const std::vector<Point2D>& ring, std::size_t& work) {
  bool found = false;
  for (std::size_t i = 1; i < ring.size(); ++i) {
    consume(work);
    const auto a = ring[i - 1], b = ring[i];
    if ((a.y > p.y) != (b.y > p.y) &&
        static_cast<long double>(p.x) < a.x + (static_cast<long double>(p.y) - a.y) * (b.x - a.x) / (b.y - a.y)) found = !found;
  }
  return found;
}
long double distance(Point2D p, Point2D a, Point2D b) {
  const long double dx = static_cast<long double>(b.x) - a.x, dy = static_cast<long double>(b.y) - a.y;
  const long double px = static_cast<long double>(p.x) - a.x, py = static_cast<long double>(p.y) - a.y;
  const auto t = std::clamp((px * dx + py * dy) / (dx * dx + dy * dy), 0.0L, 1.0L);
  return std::hypot(px - t * dx, py - t * dy);
}
void separate_ring_edges(const std::vector<Point2D>& ring, std::size_t& work) {
  constexpr double clearance = 0.0007;
  DisaRingEdgeIndex index(ring, work);
  for (std::size_t edge = 1; edge < ring.size(); ++edge) {
    consume(work);
    const auto c = ring[edge - 1], d = ring[edge];
    const Point2D low{std::min(c.x, d.x) - clearance, std::min(c.y, d.y) - clearance};
    const Point2D high{std::max(c.x, d.x) + clearance, std::max(c.y, d.y) + clearance};
    index.overlapping(low, high, [&](Point2D a, Point2D b) {
      // 简单环已拒绝非相邻共点，因此共享端点这里只可能是自身或合法连接邻边。
      if (same(a, c) || same(a, d) || same(b, c) || same(b, d)) return;
      if (std::min({distance(a, c, d), distance(b, c, d), distance(c, a, b), distance(d, a, b)}) <= clearance)
        throw GeometryUnsupported("热焊同环非邻接边间距不足以证明源圆弧没有自相切或自交");
    });
  }
}
void separate(const std::vector<std::vector<Point2D>>& contours, std::size_t& work, double clearance = 0) {
  for (std::size_t i = 0; i < contours.size(); ++i) {
    DisaRingEdgeIndex index(contours[i], work);
    for (std::size_t j = 0; j < i; ++j) {
      consume(work);
      const auto& other = contours[j];
      for (std::size_t edge = 1; edge < other.size(); ++edge) {
        consume(work);
        const auto c = other[edge - 1], d = other[edge];
        const Point2D low{std::min(c.x, d.x) - clearance, std::min(c.y, d.y) - clearance};
        const Point2D high{std::max(c.x, d.x) + clearance, std::max(c.y, d.y) + clearance};
        index.overlapping(low, high, [&](Point2D a, Point2D b) {
          if (intersects(a, b, c, d))
            throw GeometryUnsupported("热焊分片相交或接触，不能猜测并集");
          if (clearance > 0 && std::min({distance(a, c, d), distance(b, c, d), distance(c, a, b), distance(d, a, b)}) <= clearance)
            throw GeometryUnsupported("热焊分片间距不足以证明圆弧采样前仍彼此分离");
        });
      }
      if (inside(other.front(), contours[i], work) || inside(contours[i].front(), other, work))
        throw GeometryUnsupported("热焊分片重叠或嵌套，不能猜测并集");
    }
  }
}
}  // namespace

void validate_thermal_contours(const std::vector<std::vector<Point2D>>& contours, std::size_t& work) {
  if (contours.empty()) throw GeometryUnsupported("热焊盘缺少独立闭合轮廓");
  for (const auto& ring : contours) validate_simple_polygon(ring, &work);
  separate(contours, work);
  auto rounded = contours;
  for (auto& ring : rounded) for (auto& point : ring) {
    consume(work);
    point = {quantize_s_expr_decimal(point.x), quantize_s_expr_decimal(point.y)};
  }
  try { separate(rounded, work); }
  catch (const GeometryResourceLimit&) { throw; }
  catch (const std::runtime_error& error) {
    throw GeometryPrecisionLimit(std::string("量化改变热焊分片拓扑: ") + error.what());
  }
}

std::optional<FootprintPadShapeIR> project_thermal_pad_shape(const DisaPadShapeRecord& shape,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    std::vector<FootprintDiagnostic>& diagnostics) {
  const auto path = "$.PadShape." + shape.id;
  try {
    validate_geometry_segments(maps.max_curve_segments);
    std::size_t work = kGeometryMaxWork, used = 0;
    bool approximated = false;
    std::vector<bool> self_clearance;
    FootprintPadShapeIR result{};
    result.shape = "custom";
    result.source_id = shape.id;
    for (const auto& reference : shape.shapes) {
      consume(work);
      const auto polygon = std::find_if(records.polygons.begin(), records.polygons.end(),
          [&](const auto& value) { consume(work); return value.id == reference; });
      if (polygon == records.polygons.end() || !polygon->holes.empty())
        throw GeometryUnsupported("多片热焊盘只支持无内洞Polygon2D");
      std::vector<Point2D> ring;
      bool check_self_clearance = false;
      if (maps.polycurves.count(polygon->outline) || maps.line_segments.count(polygon->outline) || maps.arcs.count(polygon->outline)) {
        std::vector<Segment> segments;
        flatten(polygon->outline, maps, segments, maps.max_curve_segments, used, work);
        const bool curved = std::any_of(segments.begin(), segments.end(), [](const auto& item) { return item.computed; });
        approximated = approximated || curved;
        // 单一圆弧扫角已限制为至多整周，本身不会自交；复合曲线还需证明内部误差带分离。
        check_self_clearance = curved && segments.size() > 1;
        ring = connect_ring(segments, work);
      } else {
        if (used >= maps.max_curve_segments) throw GeometryResourceLimit("热焊分片耗尽曲线分段预算");
        if (!maps.ngons.count(polygon->outline) && !is_linear_symbol_curve(polygon->outline, maps, work))
          throw GeometryUnsupported("热焊盘尚不支持此轮廓曲线");
        ring = sample_disa_face(reference, records, maps, maps.max_curve_segments - used, work).outline;
        used += ring.size() - 1;
      }
      result.contours.push_back(std::move(ring));
      self_clearance.push_back(check_self_clearance);
    }
    validate_thermal_contours(result.contours, work);
    for (std::size_t i = 0; i < result.contours.size(); ++i)
      if (self_clearance[i]) separate_ring_edges(result.contours[i], work);
    // 两侧误差带必须分离，防止采样弦隐藏源圆弧的接触或跨越连接桥。
    if (approximated) separate(result.contours, work, 0.0007);
    auto low = result.contours.front().front(), high = low;
    for (const auto& ring : result.contours) for (const auto point : ring) {
      consume(work);
      low = {std::min(low.x, point.x), std::min(low.y, point.y)};
      high = {std::max(high.x, point.x), std::max(high.y, point.y)};
    }
    result.size = {high.x - low.x, high.y - low.y};
    result.offset = {low.x / 2 + high.x / 2, low.y / 2 + high.y / 2};
    result.approximation_error_mm = approximated ? 0.00035 : 0;
    diagnostics.push_back({"warning", "FOOTPRINT_THERMAL_COMPATIBILITY",
        "保留" + std::to_string(result.contours.size()) + "片独立自定义热焊负片及片间连接桥；按唯一端点方向连接，"
        "仅圆弧计算接点允许0.0001mm内修正，最大边界误差不超过0.00035mm；Genesis导入未验证", path});
    return result;
  } catch (const GeometryResourceLimit& error) {
    diagnostics.push_back({"blocking", "RESOURCE_LIMIT_EXCEEDED", error.what(), path});
  } catch (const GeometryPrecisionLimit& error) {
    diagnostics.push_back({"blocking", "TARGET_PRECISION_LIMIT", error.what(), path});
  } catch (const GeometryUnsupported& error) {
    diagnostics.push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED", error.what(), path});
  } catch (const std::exception& error) {
    diagnostics.push_back({"blocking", "INVALID_FOOTPRINT_GEOMETRY", error.what(), path});
  }
  return std::nullopt;
}
}  // namespace disa_converter::detail
