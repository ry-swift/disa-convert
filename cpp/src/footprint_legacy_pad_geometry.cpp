#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace disa_converter::detail {
LegacyPadNormalization legacy_pad_normalization(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaPadShapeRecord*>& shapes,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles) {
  if (!stack.name.empty() || stack.pad_stack_type != "BlindBuriedVia") return {};
  const DisaRectangleRecord* shared = nullptr;
  for (const auto& layer : stack.layer_pad_shapes) {
    if (!layer.thermal_pad.empty() || !layer.anti_pad.empty()) return {};
    const auto shape = shapes.find(layer.regular_pad);
    if (shape == shapes.end() || shape->second->shapes.size() != 1) return {};
    const auto rectangle = rectangles.find(shape->second->shapes.front());
    if (rectangle == rectangles.end() || (shared && shared != rectangle->second)) return {};
    shared = rectangle->second;
  }
  if (!shared || shared->rotation != 0 || !std::isfinite(shared->width) || !std::isfinite(shared->height) ||
      shared->width <= 0 || shared->height <= 0 ||
      !std::isfinite(shared->position.x) || !std::isfinite(shared->position.y) ||
      !std::all_of(shared->corners.begin(), shared->corners.end(),
          [](auto corner) { return corner == DisaRectangleCorner::Sharp; })) return {};
  // 旧写法以正半宽、负半高表示居中；仅容许浮点舍入，不能吞掉真实偏心。
  const auto scale = std::max({1.0, shared->width, shared->height,
                              std::abs(shared->position.x), std::abs(shared->position.y)});
  const auto tolerance = computed_endpoint_error_bound(scale);
  if (std::abs(shared->position.x - shared->width / 2) > tolerance ||
      std::abs(shared->position.y + shared->height / 2) > tolerance) return {};
  if (!stack.drill) return {shared, false};

  // 通孔只识别完整历史七层原始声明，不能让合并消除重复层后误命中。
  constexpr std::array<std::string_view, 7> names{"TopLayer", "InnerLayer", "BottomLayer",
      "TopSolderMaskLayer", "BottomSolderMaskLayer", "TopPasteMaskLayer", "BottomPasteMaskLayer"};
  if (stack.layer_pad_shapes.size() != names.size()) return {};
  std::array<bool, names.size()> seen{};
  for (const auto& layer : stack.layer_pad_shapes) {
    const auto found = std::find(names.begin(), names.end(), layer.layer);
    if (found == names.end()) return {};
    const auto index = static_cast<std::size_t>(found - names.begin());
    if (seen[index]) return {};
    seen[index] = true;
  }
  const auto& drill = *stack.drill;
  if (!drill.plated || drill.positions.size() != 1 ||
      drill.positions.front().x != 0 || drill.positions.front().y != 0) return {};
  const auto hole = circles.find(drill.hole_shape);
  if (hole == circles.end()) return {};
  const auto& circle = *hole->second;
  // 圆心与钻孔放置必须分别为零，不接受两处真实偏移互相抵消。
  if (circle.center.x != 0 || circle.center.y != 0 || !std::isfinite(circle.radius) ||
      circle.radius <= 0 || circle.radius >= std::min(shared->width, shared->height) / 2) return {};
  if (!std::isfinite(shared->chamfer_x) || !std::isfinite(shared->chamfer_y) ||
      shared->chamfer_x < 0 || shared->chamfer_y < 0) return {};
  if (shared->chamfer_x == 0 && shared->chamfer_y == 0) return {shared, false};
  const bool circle_shape = shared->chamfer_x > 0 && shared->chamfer_y > 0 &&
      std::abs(shared->width - shared->height) <= tolerance &&
      std::abs(shared->chamfer_x - shared->width / 2) <= tolerance &&
      std::abs(shared->chamfer_y - shared->width / 2) <= tolerance;
  return circle_shape ? LegacyPadNormalization{shared, true} : LegacyPadNormalization{};
}
}  // namespace disa_converter::detail
