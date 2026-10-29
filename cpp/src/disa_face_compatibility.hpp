#pragma once
#include "disa_symbol_geometry.hpp"

namespace disa_converter::detail {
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
