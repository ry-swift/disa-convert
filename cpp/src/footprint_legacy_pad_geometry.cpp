#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace disa_converter::detail {
namespace {
LegacyPadNormalization separate_mask_normalization(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaPadShapeRecord*>& shapes,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles) {
  if (stack.drill || stack.layer_pad_shapes.size() != 3) return {};
  constexpr std::array<std::string_view, 3> names{"TopLayer", "TopSolderMaskLayer", "TopPasteMaskLayer"};
  std::array<const DisaRectangleRecord*, 3> layers{};
  for (const auto& layer : stack.layer_pad_shapes) {
    if (!layer.thermal_pad.empty() || !layer.anti_pad.empty()) return {};
    const auto name = std::find(names.begin(), names.end(), layer.layer);
    if (name == names.end()) return {};
    const auto index = static_cast<std::size_t>(name - names.begin());
    if (layers[index]) return {};
    const auto shape = shapes.find(layer.regular_pad);
    if (shape == shapes.end() || shape->second->shapes.size() != 1) return {};
    const auto rectangle = rectangles.find(shape->second->shapes.front());
    if (rectangle == rectangles.end()) return {};
    layers[index] = rectangle->second;
  }
  if (layers[0] != layers[2] || layers[0] == layers[1]) return {};
  double scale = 1;
  for (const auto* rectangle : {layers[0], layers[1]}) {
    if (!rectangle || rectangle->rotation != 0 ||
        !std::isfinite(rectangle->width) || !std::isfinite(rectangle->height) ||
        rectangle->width <= 0 || rectangle->height <= 0 ||
        !std::isfinite(rectangle->position.x) || !std::isfinite(rectangle->position.y) ||
        !std::all_of(rectangle->corners.begin(), rectangle->corners.end(),
            [](auto corner) { return corner == DisaRectangleCorner::Sharp; })) return {};
    scale = std::max({scale, rectangle->width, rectangle->height,
                      std::abs(rectangle->position.x), std::abs(rectangle->position.y)});
  }
  const auto& copper = *layers[0];
  const auto& mask = *layers[1];
  const auto tolerance = computed_endpoint_error_bound(scale);
  const auto delta = mask.width - copper.width;
  if (std::abs(copper.position.x - copper.width / 2) > tolerance ||
      std::abs(copper.position.y + copper.height / 2) > tolerance ||
      delta <= 0 || mask.height <= copper.height ||
      std::abs((mask.height - copper.height) - delta) > tolerance ||
      std::abs(mask.position.x - (copper.position.x - delta)) > tolerance ||
      std::abs(mask.position.y - (copper.position.y - delta)) > tolerance) return {};
  // 沿用矩形投影的中心算术共同重基准，不能分别归零而吞掉阻焊相对偏移。
  const Point2D shift{(copper.position.x + (copper.position.x + copper.width)) / 2,
                      (copper.position.y + (copper.position.y - copper.height)) / 2};
  if (!std::isfinite(shift.x) || !std::isfinite(shift.y)) return {};
  return {&copper, false, shift};
}
}  // namespace

LegacyPadNormalization legacy_pad_normalization(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaPadShapeRecord*>& shapes,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles) {
  if (!stack.name.empty() || stack.pad_stack_type != "BlindBuriedVia") return {};
  if (const auto separate_mask = separate_mask_normalization(stack, shapes, rectangles);
      separate_mask.rectangle) return separate_mask;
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
  if (!stack.drill) {
    LegacyPadNormalization result{shared, false};
    constexpr std::array<std::string_view, 3> names{"TopLayer", "TopSolderMaskLayer", "TopPasteMaskLayer"};
    const bool unique_layers = stack.layer_pad_shapes.size() == names.size() &&
        std::all_of(names.begin(), names.end(), [&](auto name) {
          return std::count_if(stack.layer_pad_shapes.begin(), stack.layer_pad_shapes.end(),
              [&](const auto& layer) { return layer.layer == name; }) == 1;
        });
    const auto shortest = std::min(shared->width, shared->height);
    // 百分比只在完整历史三层组合中解释；普通缺省角的正尺寸仍保持原义。
    if (unique_layers && std::isfinite(shared->chamfer_x) && shared->chamfer_x == shared->chamfer_y &&
        shared->chamfer_x > shortest / 2 && shared->chamfer_x <= 100)
      result.rounded_radius = shortest * (shared->chamfer_x / 200);
    return result;
  }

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
