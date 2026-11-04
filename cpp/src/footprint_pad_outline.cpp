#include "footprint_pad_outline.hpp"
#include "disa_face_geometry.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
namespace {
constexpr double half_pi = 1.57079632679489661923;
bool oriented(std::string_view shape, Point2D size) {
  return shape != "custom" && shape != "circle" &&
      !(shape == "oval" && size.x == size.y);
}
}  // namespace

FootprintPadShapeIR project_regular_pad_outline(const std::string& source_id,
    const std::string& reference, const DisaFootprintRecordSet& records,
    const DisaSymbolMaps& curves) {
  std::size_t work = kGeometryMaxWork;
  auto face = sample_disa_face(reference, records, curves, curves.max_curve_segments, work);
  if (!face.holes.empty()) throw GeometryUnsupported("常规焊盘内洞尚无已验证的目标填充规则");
  auto low = face.outline.front(), high = low;
  for (const auto point : face.outline) {
    low = {std::min(low.x, point.x), std::min(low.y, point.y)};
    high = {std::max(high.x, point.x), std::max(high.y, point.y)};
  }
  FootprintPadShapeIR result{};
  result.size = {high.x - low.x, high.y - low.y};
  result.offset = {(low.x + high.x) / 2, (low.y + high.y) / 2};
  result.shape = "custom";
  result.source_id = source_id;
  result.outline = std::move(face.outline);
  // 曲线采样与最终旋转、制造整数舍入共享1μm总预算。
  result.approximation_error_mm = face.approximated ? 0.0009 : 0;
  return result;
}

void normalize_regular_pad_axes(FootprintPadStackIR& stack,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& curves) {
  if (common_pad_stack_frame(stack)) return;
  std::optional<double> axis;
  const auto accept = [&](std::string_view shape, Point2D size, double rotation) {
    if (!oriented(shape, size)) return true;
    if (!axis) { axis = rotation; return true; }
    return std::abs(std::remainder(rotation - *axis, half_pi)) <= 1e-12;
  };
  // 孔和负片不能用绘图轮廓替代；只把不共轴的常规层烘焙为已有单闭环custom。
  if (stack.drill_size)
    accept(drill_shape_name(stack.drill_shape), *stack.drill_size, stack.drill_rotation);
  for (const auto& layer : stack.layer_shapes)
    for (const auto* negative : {&layer.thermal_pad, &layer.anti_pad})
      if (*negative && !accept((*negative)->shape, (*negative)->size, (*negative)->rotation)) return;
  if (!axis)
    for (const auto& layer : stack.layer_shapes)
      if (layer.regular_present && oriented(layer.shape, layer.size)) { axis = layer.rotation; break; }
  if (!axis) return;
  for (auto& layer : stack.layer_shapes) {
    if (!layer.regular_present || !oriented(layer.shape, layer.size) ||
        std::abs(std::remainder(layer.rotation - *axis, half_pi)) <= 1e-12) continue;
    const auto source = std::find_if(records.pad_shapes.begin(), records.pad_shapes.end(),
        [&](const auto& value) { return value.id == layer.regular_source_id; });
    if (source == records.pad_shapes.end() || source->shapes.size() != 1)
      throw GeometryUnsupported("非共轴常规层缺少唯一源几何");
    auto outline = project_regular_pad_outline(source->id, source->shapes.front(), records, curves);
    // 保留源轮廓坐标；栈序列化再统一换基准，不能用包围盒中心差二次平移。
    layer.shape = "custom";
    layer.size = outline.size;
    layer.offset = outline.offset;
    layer.rotation = 0;
    layer.chamfer_radius = 0;
    layer.outline = std::move(outline.outline);
    layer.approximation_error_mm = outline.approximation_error_mm;
  }
}
}  // namespace disa_converter::detail
