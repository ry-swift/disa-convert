#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_face_geometry.hpp"
#include "footprint_thermal_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
namespace {
constexpr double half_pi = 1.57079632679489661923;
FootprintDiagnostic blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}
bool same_center(Point2D first, Point2D second) {
  return std::hypot(first.x - second.x, first.y - second.y) <= kGeometryTolerance - 1e-8;
}
bool round_shape(std::string_view shape, Point2D size) {
  return shape == "circle" || (shape == "oval" && std::abs(size.x - size.y) <= 1e-12);
}
}  // namespace

const DisaRectangleRecord* legacy_centered_pad_rectangle(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaPadShapeRecord*>& shapes,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles) {
  if (stack.drill || !stack.name.empty() || stack.pad_stack_type != "BlindBuriedVia") return nullptr;
  const DisaRectangleRecord* shared = nullptr;
  for (const auto& layer : stack.layer_pad_shapes) {
    if (!layer.thermal_pad.empty() || !layer.anti_pad.empty()) return nullptr;
    const auto shape = shapes.find(layer.regular_pad);
    if (shape == shapes.end() || shape->second->shapes.size() != 1) return nullptr;
    const auto rectangle = rectangles.find(shape->second->shapes.front());
    if (rectangle == rectangles.end() || (shared && shared != rectangle->second)) return nullptr;
    shared = rectangle->second;
  }
  if (!shared || shared->rotation != 0 || !std::isfinite(shared->width) || !std::isfinite(shared->height) ||
      shared->width <= 0 || shared->height <= 0 ||
      !std::isfinite(shared->position.x) || !std::isfinite(shared->position.y) ||
      !std::all_of(shared->corners.begin(), shared->corners.end(),
          [](auto corner) { return corner == DisaRectangleCorner::Sharp; })) return nullptr;
  // 旧写法以正半宽、负半高表示居中；仅容许浮点舍入，不能吞掉真实偏心。
  const auto scale = std::max({1.0, shared->width, shared->height,
                              std::abs(shared->position.x), std::abs(shared->position.y)});
  const auto tolerance = computed_endpoint_error_bound(scale);
  return std::abs(shared->position.x - shared->width / 2) <= tolerance &&
         std::abs(shared->position.y + shared->height / 2) <= tolerance ? shared : nullptr;
}

std::string_view drill_shape_name(FootprintDrillShape shape) {
  switch (shape) {
    case FootprintDrillShape::Circle: return "circle";
    case FootprintDrillShape::Oval: return "oval";
    case FootprintDrillShape::Rectangle: return "rect";
  }
  return {};
}

std::optional<FootprintPadShapeIR> project_drill_shape(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    const DisaSymbolMaps& curves, std::vector<FootprintDiagnostic>& diagnostics) {
  if (!stack.drill) return std::nullopt;
  const auto path = "$.PadStack." + stack.id + ".Drill";
  const auto& drill = *stack.drill;
  if (drill.positions.empty()) {
    diagnostics.push_back(blocking("INVALID_DISA_CARDINALITY", "钻孔必须声明至少一个 DrillArray 位置", path));
    return std::nullopt;
  }
  if (drill.positions.size() != 1) {
    diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "多孔阵列尚无原生 GFTP 单栈表达", path));
    return std::nullopt;
  }
  if (circles.find(drill.hole_shape) == circles.end() && rectangles.find(drill.hole_shape) == rectangles.end()) {
    diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE",
        "异形孔尚无已证实的原生GFTP孔形表达，禁止用外接尺寸替代", path + ".HoleShape"));
    return std::nullopt;
  }
  // 孔与铜形状复用严格几何归约；钻孔符号的宽高不能作为制造孔尺寸。
  const auto first_diagnostic = diagnostics.size();
  auto shape = project_pad_shape({drill.hole_shape, {drill.hole_shape}},
                                rectangles, circles, {}, curves, {}, diagnostics);
  for (auto index = first_diagnostic; index < diagnostics.size(); ++index)
    diagnostics[index].path = path + ".HoleShape";
  if (!shape) return std::nullopt;
  if (shape->shape != "rect" && shape->shape != "circle" && shape->shape != "oval") {
    diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED",
        "此孔形不能等价为已取证的圆孔、长圆槽孔或直角矩形孔", path + ".HoleShape"));
    return std::nullopt;
  }
  shape->offset.x += drill.positions.front().x;
  shape->offset.y += drill.positions.front().y;
  return shape;
}

std::optional<FootprintPadShapeIR> project_pad_shape(const DisaPadShapeRecord& shape,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    const std::unordered_map<std::string, const DisaStrokeRecord*>& strokes,
    const DisaSymbolMaps& curves, const DisaFootprintRecordSet& records,
    std::vector<FootprintDiagnostic>& diagnostics, bool approximate_regular_pad) {
  const auto path = "$.PadShape." + shape.id;
  const auto fail = [&](std::string message) -> std::optional<FootprintPadShapeIR> {
    diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", std::move(message), path));
    return std::nullopt;
  };
  if (shape.shapes.size() != 1) return fail("组合焊盘面尚无已验证的 GFTP 表达");
  const auto& reference = shape.shapes.front();
  try {
    const auto polygon = std::find_if(records.polygons.begin(), records.polygons.end(),
        [&](const auto& value) { return value.id == reference; });
    if (polygon != records.polygons.end()) {
      if (!polygon->holes.empty()) return fail("多边形焊盘内洞尚无已验证的 GFTP 表达");
      std::size_t work = kGeometryMaxWork;
      if (curves.ngons.find(polygon->outline) == curves.ngons.end() && !is_linear_symbol_curve(polygon->outline, curves, work))
        return fail("多边形焊盘首版仅支持直线边界");
      auto face = sample_disa_face(reference, records, curves, curves.max_curve_segments, work);
      auto low = face.outline.front(), high = low;
      for (const auto point : face.outline) {
        low = {std::min(low.x, point.x), std::min(low.y, point.y)};
        high = {std::max(high.x, point.x), std::max(high.y, point.y)};
      }
      FootprintPadShapeIR projected{};
      projected.size = {high.x - low.x, high.y - low.y};
      projected.offset = {(low.x + high.x) / 2, (low.y + high.y) / 2};
      projected.shape = "custom";
      projected.source_id = shape.id;
      projected.outline = std::move(face.outline);
      return projected;
    }
    if (const auto rectangle = rectangles.find(reference); rectangle != rectangles.end()) {
      const auto& r = *rectangle->second;
      validate_rectangle_chamfer(r);
      std::string native_shape = "rect";
      double chamfer_radius = 0;
      double approximation_error = 0;
      if (rectangle_has_chamfer(r)) {
        (void)rectangle_outline(r, curves.max_curve_segments);
        const auto all_corners = [&](DisaRectangleCorner corner) {
          return std::all_of(r.corners.begin(), r.corners.end(), [&](auto value) { return value == corner; });
        };
        if (all_corners(DisaRectangleCorner::LineSegment) && r.chamfer_x == r.chamfer_y) {
          native_shape = "chamferedrect";
          chamfer_radius = r.chamfer_x;
        } else if (all_corners(DisaRectangleCorner::Elliptic) && r.chamfer_x == r.chamfer_y) {
          // 同框圆角矩形与长圆的支撑函数差在45度最大；5μm为用户选定工程容差。
          approximation_error = (std::min(r.width, r.height) / 2 - r.chamfer_x) * (std::sqrt(2.0) - 1);
          if (approximation_error > 0 && (!approximate_regular_pad ||
              approximation_error > kPadApproximationTolerance))
            return fail("此圆角焊盘不能精确归约，或形状近似误差超过0.005mm");
          native_shape = r.width == r.height ? "circle" : "oval";
          if (approximation_error > 0)
            diagnostics.push_back({"warning", "FOOTPRINT_PAD_APPROXIMATED",
                "圆角矩形近似为原生" + native_shape + "，最大形状偏差约" +
                    std::to_string(approximation_error) + "mm；与放置量化合计不得超过0.005mm", path});
        } else return fail("此倒角焊盘不能等价为已取证的原生切角或长圆形状");
      }
      const auto corners = rectangle_corners(r.position, r.width, r.height, r.rotation);
      const auto quarter = std::round(r.rotation / half_pi);
      const bool swap = std::abs(std::remainder(quarter, 2.0)) > 0.5;
      FootprintPadShapeIR projected{};
      projected.size = swap ? Point2D{r.height, r.width} : Point2D{r.width, r.height};
      projected.offset = {(corners[0].x + corners[2].x) / 2, (corners[0].y + corners[2].y) / 2};
      projected.shape = std::move(native_shape);
      projected.source_id = shape.id;
      projected.rotation = r.rotation - quarter * half_pi;
      projected.chamfer_radius = chamfer_radius;
      projected.approximation_error_mm = approximation_error;
      return projected;
    }
    if (const auto circle = circles.find(reference); circle != circles.end()) {
      const auto& c = *circle->second;
      return FootprintPadShapeIR{{c.radius * 2, c.radius * 2}, c.center, "circle", shape.id, 0, 0, {}};
    }
    const auto stroke = strokes.find(reference);
    if (stroke == strokes.end()) return fail("焊盘面尚无已验证的 GFTP 原生形状映射");
    std::size_t work = kGeometryMaxWork;
    if (!is_linear_symbol_curve(stroke->second->curve, curves, work))
      return fail("弯曲 Stroke 焊盘尚无原生等价形状");
    const auto points = sample_symbol_curve(stroke->second->curve, curves, curves.max_curve_segments, 0, &work);
    if (points.empty() || !std::isfinite(stroke->second->width) || stroke->second->width <= 0)
      return fail("Stroke 焊盘需要正笔画宽度与有效曲线");
    const auto origin = points.front();
    const auto far = std::find_if(points.begin(), points.end(), [&](Point2D point) {
      return std::hypot(point.x - origin.x, point.y - origin.y) > 1e-12;
    });
    if (far == points.end())
      return FootprintPadShapeIR{{stroke->second->width, stroke->second->width},
                                 origin, "circle", shape.id, 0, 0, {}};
    const auto length = std::hypot(far->x - origin.x, far->y - origin.y);
    const Point2D axis{(far->x - origin.x) / length, (far->y - origin.y) / length};
    double low = 0, high = 0;
    for (const auto point : points) {
      const Point2D delta{point.x - origin.x, point.y - origin.y};
      if (std::abs(delta.x * axis.y - delta.y * axis.x) > 1e-10)
        return fail("非共线 Stroke 不能替换为原生 oval 焊盘");
      const auto position = delta.x * axis.x + delta.y * axis.y;
      low = std::min(low, position);
      high = std::max(high, position);
    }
    const auto center = (low + high) / 2;
    return FootprintPadShapeIR{{high - low + stroke->second->width, stroke->second->width},
        {origin.x + center * axis.x, origin.y + center * axis.y}, "oval", shape.id,
        std::atan2(axis.y, axis.x), 0, {}};
  } catch (const GeometryResourceLimit& error) {
    diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what(), path));
  } catch (const GeometryPrecisionLimit& error) {
    diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what(), path));
  } catch (const std::exception& error) {
    diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what(), path));
  }
  return std::nullopt;
}

std::optional<FootprintPadFrame> common_pad_stack_frame(const FootprintPadStackIR& stack) {
  FootprintPadFrame frame;
  bool center_found = false, rotation_found = false;
  std::optional<Point2D> copper_center;
  const auto accept = [&](Point2D size, Point2D offset, std::string_view shape, double rotation) {
    if (!std::isfinite(offset.x) || !std::isfinite(offset.y) || !std::isfinite(rotation)) return false;
    if (!center_found) { frame.center = offset; center_found = true; }
    if (!same_center(frame.center, offset)) frame.shape_offsets = true;
    if (shape == "custom" || round_shape(shape, size)) return true;
    if (!rotation_found) { frame.rotation = rotation; rotation_found = true; return true; }
    return std::abs(std::remainder(rotation - frame.rotation, half_pi)) <= 1e-12;
  };
  if (stack.layer_shapes.empty() && !accept(stack.size, {}, stack.shape, 0)) return std::nullopt;
  for (const auto& layer : stack.layer_shapes) {
    if (!copper_center && layer.regular_present &&
        (layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu")) copper_center = layer.offset;
    if (layer.regular_present && !accept(layer.size, layer.offset, layer.shape, layer.rotation)) return std::nullopt;
    for (const auto* negative : {&layer.thermal_pad, &layer.anti_pad})
      if (*negative && !accept((*negative)->size, (*negative)->offset, (*negative)->shape, (*negative)->rotation))
        return std::nullopt;
  }
  if (stack.drill_size) {
    if (!accept(*stack.drill_size, stack.drill_offset, drill_shape_name(stack.drill_shape), stack.drill_rotation))
      return std::nullopt;
  }
  // 原共心路径不增加偏移字段；独立中心使用孔心或首个正铜形状作为实际锚点。
  if (frame.shape_offsets) frame.center = stack.drill_size ? stack.drill_offset : copper_center.value_or(frame.center);
  return frame;
}

Point2D native_pad_shape_offset(Point2D offset, FootprintPadFrame frame) {
  if (!frame.shape_offsets) return {};
  const auto x = offset.x - frame.center.x, y = offset.y - frame.center.y;
  Point2D local{std::cos(frame.rotation) * x + std::sin(frame.rotation) * y,
                -std::sin(frame.rotation) * x + std::cos(frame.rotation) * y};
  constexpr double limit = static_cast<double>(std::numeric_limits<long long>::max()) / 1000000.0;
  if (!std::isfinite(local.x) || !std::isfinite(local.y) || std::abs(local.x) >= limit || std::abs(local.y) >= limit)
    throw GeometryPrecisionLimit("焊盘局部偏移超出原生制造整数范围");
  return {std::round(local.x * 1000000.0) / 1000000.0, std::round(local.y * 1000000.0) / 1000000.0};
}

std::vector<Point2D> native_pad_polygon(const std::vector<Point2D>& outline, FootprintPadFrame frame) {
  validate_simple_polygon(outline);
  std::vector<Point2D> local;
  local.reserve(outline.size());
  for (const auto point : outline) {
    const auto x = point.x - frame.center.x, y = point.y - frame.center.y;
    local.push_back({std::cos(frame.rotation) * x + std::sin(frame.rotation) * y,
                     -std::sin(frame.rotation) * x + std::cos(frame.rotation) * y});
  }
  // 在最终栈坐标系检查量化，防止旋转后把凹口、短边或窄颈压塌。
  validate_simple_polygon(local);
  // 与拓扑校验使用同一量化函数，避免半格顶点的不同舍入规则改变绕向。
  for (auto& point : local)
    point = {quantize_s_expr_decimal(point.x), quantize_s_expr_decimal(point.y)};
  validate_simple_polygon(local);
  return local;
}

void validate_native_pad_precision(const FootprintPadIR& pad, const FootprintPadStackIR* stack,
                                   FootprintPadFrame frame) {
  constexpr double degrees_per_radian = 57.2957795130823208768;
  const double source_angle = pad.at.rotation / degrees_per_radian;
  const Point2D center{pad.at.x + std::cos(source_angle) * frame.center.x - std::sin(source_angle) * frame.center.y,
                       pad.at.y + std::sin(source_angle) * frame.center.x + std::cos(source_angle) * frame.center.y};
  // 放置坐标与目标六位输出一致；角度仍保留原四位量化。
  const double native_degrees = std::round((pad.at.rotation + frame.rotation * degrees_per_radian) * 10000.0) / 10000.0;
  const double native_angle = native_degrees / degrees_per_radian;
  const double position_error = std::hypot(center.x - quantize_s_expr_decimal(center.x),
                                          center.y - quantize_s_expr_decimal(center.y));
  const auto check = [&](std::string_view shape, Point2D size, Point2D offset, double local_rotation,
                         double chamfer_radius = 0.0, double approximation_error = 0.0) {
    const Point2D delta{std::round(size.x * 1000000.0) / 1000000.0 - size.x,
                         std::round(size.y * 1000000.0) / 1000000.0 - size.y};
    double size_error = std::hypot(delta.x, delta.y) / 2;
    if (shape == "circle") size_error = std::abs(delta.x) / 2;
    if (shape == "oval")
      size_error = size.x >= size.y ? std::abs(delta.x) / 2 + std::abs(delta.y)
                                    : std::abs(delta.y) / 2 + std::abs(delta.x);
    if (shape == "chamferedrect")
      size_error += std::sqrt(2.0) * std::abs(std::round(chamfer_radius * 1000000.0) / 1000000.0 - chamfer_radius);
    const double angle_error = std::remainder(native_degrees / degrees_per_radian - source_angle - local_rotation,
                                               half_pi);
    const double rotation_error = round_shape(shape, size) ? 0 :
        std::hypot(size.x, size.y) * std::abs(std::sin(angle_error / 2));
    double center_error = position_error + std::hypot(offset.x - frame.center.x, offset.y - frame.center.y);
    if (frame.shape_offsets) {
      const auto local = native_pad_shape_offset(offset, frame);
      const Point2D actual{quantize_s_expr_decimal(center.x) + std::cos(native_angle) * local.x - std::sin(native_angle) * local.y,
                            quantize_s_expr_decimal(center.y) + std::sin(native_angle) * local.x + std::cos(native_angle) * local.y};
      const Point2D expected{pad.at.x + std::cos(source_angle) * offset.x - std::sin(source_angle) * offset.y,
                              pad.at.y + std::sin(source_angle) * offset.x + std::cos(source_angle) * offset.y};
      center_error = std::hypot(actual.x - expected.x, actual.y - expected.y);
    }
    // 形状近似与所有量化共享总预算；未近似对象仍沿用原1μm预算。
    const double total = approximation_error + center_error + size_error + rotation_error;
    const double limit = approximation_error > 0 ? kPadApproximationTolerance : kGeometryTolerance - 1e-8;
    if (!std::isfinite(native_degrees) || !std::isfinite(total) || total > limit)
      throw GeometryPrecisionLimit(approximation_error > 0 ? "焊盘形状近似与放置量化的总轮廓误差超过0.005mm" :
          "焊盘原生位置、角度与制造尺寸量化后的轮廓误差超过0.001mm");
  };
  if (!stack) {
    check(pad.shape, pad.size, {}, 0);
    if (pad.drill_size) check(drill_shape_name(pad.drill_shape), *pad.drill_size, {}, pad.drill_rotation);
    return;
  }
  // 隐式层形状仍以源锚点为中心，孔心重基准不能改变其源位置。
  if (stack->layer_shapes.empty()) check(stack->shape, stack->size, {}, 0);
  const auto check_contour = [&](const std::vector<Point2D>& outline, double shape_error) {
    const auto local = native_pad_polygon(outline, frame);
    for (std::size_t i = 0; i < local.size(); ++i) {
      const auto source = outline[i];
      const Point2D actual{quantize_s_expr_decimal(center.x) + std::cos(native_angle) * local[i].x - std::sin(native_angle) * local[i].y,
                           quantize_s_expr_decimal(center.y) + std::sin(native_angle) * local[i].x + std::cos(native_angle) * local[i].y};
      const Point2D expected{pad.at.x + std::cos(source_angle) * source.x - std::sin(source_angle) * source.y,
                             pad.at.y + std::sin(source_angle) * source.x + std::cos(source_angle) * source.y};
      if (!std::isfinite(actual.x) || !std::isfinite(actual.y) ||
          shape_error + std::hypot(actual.x - expected.x, actual.y - expected.y) > kGeometryTolerance - 1e-8)
        throw GeometryPrecisionLimit("多边形焊盘形状、放置与顶点量化总误差超过0.001mm");
    }
    return local;
  };
  for (const auto& layer : stack->layer_shapes) {
    if (layer.regular_present && layer.shape == "custom") check_contour(layer.outline, 0);
    else if (layer.regular_present)
      check(layer.shape, layer.size, layer.offset, layer.rotation, layer.chamfer_radius, layer.approximation_error_mm);
    for (const auto* negative : {&layer.thermal_pad, &layer.anti_pad})
      if (*negative) {
        if ((*negative)->shape == "custom") {
          std::vector<std::vector<Point2D>> native_contours;
          for (const auto& ring : (*negative)->contours)
            native_contours.push_back(check_contour(ring, (*negative)->approximation_error_mm));
          std::size_t work = kGeometryMaxWork;
          validate_thermal_contours(native_contours, work);
        } else check((*negative)->shape, (*negative)->size, (*negative)->offset, (*negative)->rotation,
                     (*negative)->chamfer_radius);
      }
  }
  if (stack->drill_size)
    check(drill_shape_name(stack->drill_shape), *stack->drill_size, stack->drill_offset, stack->drill_rotation);
}
}  // namespace disa_converter::detail
