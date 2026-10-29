#pragma once
#include "disa_symbol_geometry.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <map>

namespace disa_converter::detail {
inline bool finite_fill_point(Point2D p) { return std::isfinite(p.x) && std::isfinite(p.y); }

inline bool graphic_fill_layer(std::string_view layer) {
  return layer == "TopSilkscreenLayer" || layer == "BottomSilkscreenLayer" ||
      layer == "TopAssemblyLayer" || layer == "DocumentLayer";
}

inline bool empty_axis_fill(const std::string& reference, const DisaSymbolMaps& maps) {
  const auto curve = maps.polycurves.find(reference);
  if (curve == maps.polycurves.end() || curve->second->curves.empty()) return false;
  std::optional<Point2D> first, previous;
  bool vertical = true, horizontal = true;
  for (const auto& ref : curve->second->curves) {
    const auto line = maps.line_segments.find(ref);
    if (line == maps.line_segments.end()) return false;
    const auto a = line->second->start, b = line->second->end;
    if (!finite_fill_point(a) || !finite_fill_point(b)) return false;
    if (previous && (previous->x != a.x || previous->y != a.y)) return false;
    if (!first) first = a;
    vertical = vertical && a.x == first->x && b.x == first->x;
    horizontal = horizontal && a.y == first->y && b.y == first->y;
    previous = b;
  }
  return (vertical || horizontal) && previous->x == first->x && previous->y == first->y;
}

inline std::optional<DisaSymbolPolycurveRecord> cancel_graphic_retrace(
    const std::string& reference, const DisaSymbolMaps& maps) {
  const auto found = maps.polycurves.find(reference);
  if (found == maps.polycurves.end()) return std::nullopt;
  auto result = *found->second;
  result.curves.clear();
  for (const auto& ref : found->second->curves) {
    const auto next = maps.line_segments.find(ref);
    if (next != maps.line_segments.end() &&
        (!finite_fill_point(next->second->start) || !finite_fill_point(next->second->end))) return std::nullopt;
    const auto prev = result.curves.empty() ? maps.line_segments.end() : maps.line_segments.find(result.curves.back());
    if (prev != maps.line_segments.end() && next != maps.line_segments.end()) {
      const auto& a = *prev->second;
      const auto& b = *next->second;
      if (a.start.x == b.end.x && a.start.y == b.end.y && a.end.x == b.start.x && a.end.y == b.start.y) {
        result.curves.pop_back();
        continue;
      }
    }
    result.curves.push_back(ref);
  }
  // 无描边的图形Fill中往返边不贡献面积；铜层、孔、禁布与普通线条不使用此规则。
  if (result.curves.size() < 3 || result.curves.size() == found->second->curves.size()) return std::nullopt;
  return result;
}

inline std::optional<std::vector<std::vector<Point2D>>> split_graphic_loops(
    const std::string& reference, const DisaSymbolMaps& maps, std::size_t max_segments, std::size_t& work) {
  const auto found = maps.polycurves.find(reference);
  if (found == maps.polycurves.end() || found->second->curves.size() > max_segments) return std::nullopt;
  const auto spend = [&] {
    if (work == 0) throw GeometryResourceLimit("接触闭环检查超过共享工作预算");
    --work;
  };
  std::vector<std::vector<Point2D>> rings;
  std::vector<Point2D> pending;
  using Key = std::pair<double, double>;
  const auto compare = [&](const Key& a, const Key& b) { spend(); return a < b; };
  std::map<Key, std::size_t, decltype(compare)> indices(compare);
  const auto same = [](Point2D a, Point2D b) { return a.x == b.x && a.y == b.y; };
  for (const auto& ref : found->second->curves) {
    spend();
    const auto line = maps.line_segments.find(ref);
    if (line == maps.line_segments.end()) return std::nullopt;
    const auto a = line->second->start, b = line->second->end;
    if (!finite_fill_point(a) || !finite_fill_point(b)) return std::nullopt;
    if (pending.empty()) { pending.push_back(a); indices[{a.x, a.y}] = 0; }
    if (!same(a, pending.back())) return std::nullopt;
    if (same(a, b)) continue;
    const auto repeat = indices.find({b.x, b.y});
    if (repeat != indices.end()) {
      const auto start = repeat->second;
      std::vector<Point2D> ring(pending.begin() + start, pending.end());
      ring.push_back(b);
      if (ring.size() < 4) return std::nullopt;
      for (std::size_t i = start + 1; i < pending.size(); ++i) {
        spend();
        indices.erase({pending[i].x, pending[i].y});
      }
      pending.resize(start + 1);
      rings.push_back(std::move(ring));
    } else {
      indices[{b.x, b.y}] = pending.size();
      pending.push_back(b);
    }
  }
  if (pending.size() != 1 || rings.size() < 2) return std::nullopt;
  struct Box { Point2D low, high; };
  for (bool grid : {false, true}) {
    std::vector<Box> boxes;
    for (const auto& ring : rings) {
      Box box{ring.front(), ring.front()};
      if (grid) box.low = box.high = {quantize_s_expr_decimal(box.low.x), quantize_s_expr_decimal(box.low.y)};
      for (auto p : ring) {
        spend();
        if (grid) p = {quantize_s_expr_decimal(p.x), quantize_s_expr_decimal(p.y)};
        box.low = {std::min(box.low.x, p.x), std::min(box.low.y, p.y)};
        box.high = {std::max(box.high.x, p.x), std::max(box.high.y, p.y)};
      }
      for (const auto& previous : boxes) {
        spend();
        const auto x = std::min(box.high.x, previous.high.x) - std::max(box.low.x, previous.low.x);
        const auto y = std::min(box.high.y, previous.high.y) - std::max(box.low.y, previous.low.y);
        // 保守子集：包围盒只允许分离或单点相接，避免猜测交叉、重叠、嵌套的填充规则。
        if (x >= 0 && y >= 0 && (x != 0 || y != 0)) return std::nullopt;
      }
      boxes.push_back(box);
    }
  }
  for (const auto& ring : rings) validate_simple_polygon(ring, &work);
  return rings;
}

// 仅取消完全相反且在末尾仍有覆盖的前缀；剩余轮廓仍经过简单面、量化及面积校验。
inline std::optional<DisaSymbolPolycurveRecord> covered_retrace(
    const std::string& reference, const DisaSymbolMaps& maps) {
  const auto found = maps.polycurves.find(reference);
  if (found == maps.polycurves.end()) return std::nullopt;
  const auto& refs = found->second->curves;
  if (refs.size() < 4 || refs.back() != refs[1]) return std::nullopt;
  const auto first = maps.line_segments.find(refs[0]), second = maps.line_segments.find(refs[1]);
  if (first == maps.line_segments.end() || second == maps.line_segments.end()) return std::nullopt;
  const auto& a = *first->second;
  const auto& b = *second->second;
  const auto same = [](Point2D p, Point2D q) { return p.x == q.x && p.y == q.y; };
  if (same(a.start, a.end) || !same(a.start, b.end) || !same(a.end, b.start)) return std::nullopt;
  auto result = *found->second;
  result.curves.erase(result.curves.begin(), result.curves.begin() + 2);
  return result;
}
}
