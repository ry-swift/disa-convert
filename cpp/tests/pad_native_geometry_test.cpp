#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace disa_converter;
namespace {
constexpr double pi = 3.14159265358979323846;
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  for (const auto& item : node.items)
    if (item.is_list() && !item.items.empty() && item.items.front().value == name) return item;
  throw std::runtime_error("目标缺少节点: " + std::string(name));
}
double number(const SExprNode& node, std::size_t index = 1) {
  return std::stod(node.items.at(index).value);
}
void close(double actual, double expected, const std::string& label, double tolerance = 0.000051) {
  require(std::abs(actual - expected) <= tolerance, label + " 与独立几何期望不一致");
}
DisaFootprintRecordSet records(std::string geometry = "rect") {
  DisaFootprintRecordSet value;
  value.footprints.push_back({.id = "f", .name = "native-pad", .pads = {"pad"}});
  value.pads.push_back({.id = "pad", .location = {3, 4}, .number = "1", .pad_stack = "stack",
                        .rotation = pi / 2});
  value.pad_stacks.push_back({.id = "stack", .name = "stack", .pad_stack_type = "BlindBuriedVia",
      .layer_pad_shapes = {{.layer = "TopLayer", .regular_pad = "shape"},
                          {.layer = "TopSolderMaskLayer", .regular_pad = "shape"},
                          {.layer = "TopPasteMaskLayer", .regular_pad = "shape"}}});
  value.pad_shapes.push_back({.id = "shape", .shapes = {std::move(geometry)}});
  value.rectangles.push_back({.id = "rect", .position = {0, 0}, .width = 2, .height = 1});
  value.circles.push_back({.id = "circle", .center = {2, -1}, .radius = 1});
  return value;
}
FootprintPackageIR project(const DisaFootprintRecordSet& source) {
  std::vector<FootprintDiagnostic> diagnostics;
  auto result = footprint_package_from_disa_records(source, diagnostics);
  require(diagnostics.empty(), diagnostics.empty() ? "" : diagnostics.front().message);
  return result;
}
SExprNode exported(const FootprintPackageIR& input) {
  const auto output = export_gftp(input);
  require(output.ok, output.diagnostics.empty() ? "导出失败" : output.diagnostics.front().message);
  return parse_s_expr_document(output.content).expressions.front();
}
void common_center_rotates_once() {
  const auto input = project(records());
  require(input.footprints.front().pads.front().at.x == 3 && input.footprints.front().pads.front().at.y == 4,
          "IR 必须保存源放置锚点，不能提前叠加局部偏移");
  const auto target = exported(input);
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3.5, "旋转后焊盘中心X");
  close(number(at, 2), -5, "旋转后焊盘中心Y");
  close(number(at, 3), 90, "放置角度");
  const auto& stack = child(target, "gpadstack");
  const auto& rectangle = child(child(child(stack, "design_layer"), "regularpad"), "rectangle");
  close(number(child(rectangle, "width")), 2000000, "原生矩形宽度", 0);
  close(number(child(rectangle, "height")), 1000000, "原生矩形高度", 0);
  require(std::none_of(rectangle.items.begin(), rectangle.items.end(), [](const auto& item) {
    return item.is_list() && !item.items.empty() && item.items.front().value == "offsetX";
  }), "原共心路径不能额外写入偏移字段");
  require(child(stack, "type").items.at(1).value == "smd", "原生类型必须由实际孔几何决定");
  auto mismatch = input;
  mismatch.footprints.front().pad_stacks.front().layer_shapes[1].offset.x += 0.1;
  const auto shifted = exported(mismatch);
  const auto& mask = child(child(child(shifted, "gpadstack"), "mask_layer"), "rectangle");
  close(number(child(mask, "offsetX")), 100000, "独立阻焊偏移X", 0);
  close(number(child(mask, "offsetY")), 0, "独立阻焊偏移Y", 0);
  close(number(child(child(shifted, "pad"), "at")), 3.5, "独立层不能移动正铜锚点");
}
void local_rotation_is_part_of_native_pad_frame() {
  auto source = records();
  source.rectangles.front().rotation = pi / 6;
  source.rectangles.front().position = {-std::sqrt(3.0) / 2 - 0.25, -0.5 + std::sqrt(3.0) / 4};
  source.pads.front().rotation = pi / 4;
  const auto target = exported(project(source));
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3, "局部旋转居中X");
  close(number(at, 2), -4, "局部旋转居中Y");
  close(number(at, 3), 75, "局部与放置旋转合成");
}
void circular_drill_uses_the_shared_center_and_plating() {
  for (const bool plated : {false, true}) {
    auto source = records("circle");
    source.circles.push_back({.id = "hole", .center = {1, -1}, .radius = 0.25});
    source.pad_stacks.front().drill = DisaDrillRecord{.hole_shape = "hole", .plated = plated,
        .positions = {{1, 0}}, .hole_tolerance = Point2D{0.1, 0.2},
        .figure = DisaDrillFigureRecord{.type = "Triangle", .characters = "A", .width = 1, .height = 2}};
    const auto input = project(source);
    const auto target = exported(input);
    const auto& at = child(child(target, "pad"), "at");
    close(number(at), 4, "共同偏移圆孔X");
    close(number(at, 2), -6, "共同偏移圆孔Y");
    const auto& stack = child(target, "gpadstack");
    require(child(stack, "type").items.at(1).value == "through-pin", "有孔时须输出原生通孔几何");
    const auto& drill = child(stack, "drill");
    close(number(child(drill, "size")), 500000, "圆孔直径X", 0);
    close(number(child(drill, "size"), 2), 500000, "圆孔直径Y", 0);
    close(number(child(drill, "plating")), plated ? 0 : 1, "金属化", 0);
    auto mismatch = input;
    mismatch.footprints.front().pad_stacks.front().drill_offset.y += 0.1;
    const auto shifted = exported(mismatch);
    close(number(child(child(shifted, "pad"), "at")), 3.9, "独立孔中心作为原生锚点");
    close(number(child(child(shifted, "pad"), "at"), 2), -6, "独立孔中心Y");
    const auto& copper = child(child(child(child(shifted, "gpadstack"), "design_layer"), "regularpad"), "circle");
    close(number(child(copper, "offsetX")), 0, "孔与正铜相对偏移X", 0);
    close(number(child(copper, "offsetY")), 100000, "孔与正铜相对偏移Y", 0);
    source.pad_stacks.front().drill->positions.push_back({2, 0});
    std::vector<FootprintDiagnostic> diagnostics;
    footprint_package_from_disa_records(source, diagnostics);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& item) {
      return item.code == "TARGET_SEMANTICS_UNCONFIRMED";
    }), "多孔阵列尚无原生表达时必须保留明确失败");
  }
}
void implicit_layers_keep_the_source_center_with_an_offset_drill() {
  FootprintIR footprint;
  footprint.name = "implicit-offset";
  footprint.pad_stacks.push_back({.id = "stack", .name = "stack", .type = "through-pin", .size = {2, 1},
      .shape = "rect", .drill_size = Point2D{0.5, 0.5}, .layers = {"F.Cu"}, .drill_offset = {1, 0}});
  footprint.pads.push_back({.number = "1", .pad_stack = "stack", .type = "thru_hole", .at = {3, 4, 90}});
  FootprintPackageIR package;
  package.footprints.push_back(std::move(footprint));
  const auto target = exported(package);
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3, "隐式层孔心X");
  close(number(at, 2), -5, "隐式层孔心Y");
  const auto& rectangle = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "rectangle");
  close(number(child(rectangle, "offsetX")), -1000000, "隐式层保留源中心", 0);
  close(number(child(rectangle, "offsetY")), 0, "隐式层源中心Y", 0);
}
void straight_stroke_becomes_native_oval() {
  auto source = records("stroke");
  source.strokes.push_back({.id = "stroke", .curve = "segment", .width = 1});
  source.line_segments.push_back({.id = "segment", .start = {0, 0}, .end = {2, 0}});
  const auto target = exported(project(source));
  const auto& oval = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "oval");
  close(number(child(oval, "width")), 3000000, "胶囊总长度", 0);
  close(number(child(oval, "height")), 1000000, "胶囊总宽度", 0);
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3, "胶囊中心X");
  close(number(at, 2), -5, "胶囊中心Y");
  close(number(at, 3), 90, "胶囊方向");
  source.line_segments.front().end = {2, 2};
  const auto rotated = exported(project(source));
  close(number(child(child(rotated, "pad"), "at"), 3), 135, "斜线胶囊原生方向");
  source.line_segments.push_back({.id = "second", .start = {2, 2}, .end = {3, 2}});
  source.polycurves.push_back({.id = "bent", .curves = {"segment", "second"}});
  source.strokes.front().curve = "bent";
  std::vector<FootprintDiagnostic> diagnostics;
  footprint_package_from_disa_records(source, diagnostics);
  require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& item) {
    return item.code == "TARGET_SEMANTICS_UNCONFIRMED";
  }), "折线Stroke不能按单oval近似成功");
}
void orthogonal_shapes_share_native_axes_without_losing_dimensions() {
  auto input = project(records());
  auto& stack = input.footprints.front().pad_stacks.front();
  stack.layer_shapes[1].shape = "oval";
  stack.layer_shapes[1].rotation = pi / 2;
  stack.layer_shapes[1].size = {3, 0.5};
  stack.layer_shapes[0].thermal_pad = FootprintPadShapeIR{.size = {4, 1}, .offset = {1, -0.5},
                                                        .shape = "oval", .rotation = pi / 2};
  stack.layer_shapes[0].anti_pad = FootprintPadShapeIR{.size = {5, 0.75}, .offset = {1, -0.5},
                                                     .shape = "rect", .rotation = pi / 2};
  const auto target = exported(input);
  const auto& native = child(target, "gpadstack");
  const auto& thermal = child(child(child(native, "design_layer"), "theramlpad"), "oval");
  close(number(child(thermal, "width")), 1000000, "热焊盘90度后宽度", 0);
  close(number(child(thermal, "height")), 4000000, "热焊盘90度后高度", 0);
  const auto& anti = child(child(child(native, "design_layer"), "antipad"), "rectangle");
  close(number(child(anti, "width")), 750000, "矩形隔离形状90度后宽度", 0);
  close(number(child(anti, "height")), 5000000, "矩形隔离形状90度后高度", 0);
  const auto& mask = child(child(native, "mask_layer"), "oval");
  close(number(child(mask, "width")), 500000, "阻焊90度后宽度", 0);
  close(number(child(mask, "height")), 3000000, "阻焊90度后高度", 0);
  stack.layer_shapes[1].rotation = pi / 3;
  require(!export_gftp(input).ok, "不同局部轴不能静默统一方向");
}
void independent_offsets_follow_the_shared_rotated_frame() {
  auto input = project(records());
  auto& footprint = input.footprints.front();
  footprint.pads.front().at.rotation = 45;
  auto& stack = footprint.pad_stacks.front();
  for (auto& layer : stack.layer_shapes) layer.rotation = pi / 6;
  const auto shifted = [](double x, double y) {
    return Point2D{1 + std::sqrt(3.0) / 2 * x - 0.5 * y,
                    -0.5 + 0.5 * x + std::sqrt(3.0) / 2 * y};
  };
  stack.layer_shapes[1].offset = shifted(0.2, -0.3);
  stack.layer_shapes[0].thermal_pad = FootprintPadShapeIR{.size = {3, 1}, .offset = shifted(-0.4, 0.5),
      .shape = "oval", .rotation = pi / 6};
  stack.layer_shapes[0].anti_pad = FootprintPadShapeIR{.size = {5, 0.5}, .offset = shifted(0.6, -0.7),
      .shape = "rect", .rotation = pi / 6 + pi / 2};
  const auto target = exported(input);
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3 + 1.5 / std::sqrt(2.0), "共轴偏移只按源放置角旋转一次");
  close(number(at, 2), -4 - 0.5 / std::sqrt(2.0), "共轴偏移锚点Y");
  close(number(at, 3), 75, "原生共同角度");
  const auto& native = child(target, "gpadstack");
  const auto& mask = child(child(native, "mask_layer"), "rectangle");
  close(number(child(mask, "offsetX")), 200000, "旋转局部阻焊偏移X", 0);
  close(number(child(mask, "offsetY")), 300000, "旋转局部阻焊偏移Y", 0);
  const auto& design = child(native, "design_layer");
  const auto& thermal = child(child(design, "theramlpad"), "oval");
  close(number(child(thermal, "offsetX")), -400000, "热焊盘独立偏移X", 0);
  close(number(child(thermal, "offsetY")), -500000, "热焊盘独立偏移Y", 0);
  const auto& anti = child(child(design, "antipad"), "rectangle");
  close(number(child(anti, "offsetX")), 600000, "隔离形状独立偏移X", 0);
  close(number(child(anti, "offsetY")), 700000, "隔离形状独立偏移Y", 0);
  close(number(child(anti, "width")), 500000, "共轴90度差继续交换宽高", 0);
}
void direct_ir_cannot_emit_invalid_manufacturing_values() {
  const auto valid = project(records());
  auto rejected = [&](FootprintPackageIR input, const std::string& label) {
    const auto output = export_gftp(input);
    require(!output.ok && output.content.empty(), label);
  };
  auto input = valid;
  input.footprints.front().pad_stacks.front().layer_shapes[0].shape = "circle";
  rejected(input, "不等宽高圆形不能忽略第二尺寸");
  input.footprints.front().pad_stacks.front().layer_shapes[0].shape = "square";
  rejected(input, "不等宽高正方形不能作为制造几何输出");
  for (const auto value : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
    input = valid;
    input.footprints.front().pads.front().at.rotation = value;
    rejected(input, "非有限角度不能以普通S表达式atom漏过语法回读");
    input = valid;
    input.footprints.front().pads.front().at.x = value;
    rejected(input, "非有限放置点不能生成有效产物");
  }
  input = valid;
  input.footprints.front().pad_stacks.front().layer_shapes[0].size.x = 0.00000049;
  rejected(input, "制造尺寸不能经百万分之一毫米整数舍入后归零");
  input.footprints.front().pad_stacks.front().layer_shapes[0].size.x = 0.000001;
  const auto target = exported(input);
  const auto& rectangle = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "rectangle");
  close(number(child(rectangle, "width")), 1, "最小原生制造单位", 0);
}
void angle_quantization_has_a_combined_global_error_budget() {
  for (const auto* shape : {"rect", "oval"}) {
    auto input = project(records());
    auto& footprint = input.footprints.front();
    for (auto& layer : footprint.pad_stacks.front().layer_shapes) {
      layer.shape = shape;
      layer.size = {50000.00000049, 1};
      layer.offset = {0, 0};
    }
    // 六位坐标保留真实的舍入余量，使位置、尺寸与角度各自合格但累计越界。
    footprint.pads.front().at = {0.00000049, 0.00000049, 0.0000021};
    require(export_gftp(input).ok, "位置和长焊盘角度量化合计未超差时应通过");
    footprint.pads.front().at.rotation = 0.00000229;
    const auto rejected = export_gftp(input);
    require(!rejected.ok && rejected.content.empty() &&
            rejected.diagnostics.front().code == "TARGET_PRECISION_LIMIT",
            "必须合计位置与角度量化，而非分别判断各自小于0.001mm");
    footprint.pads.front().at.rotation = 45;
    require(export_gftp(input).ok, "可精确表示角度的大尺寸矩形或长圆不能被粗略尺寸上限拒绝");
    footprint.pads.front().at.rotation = 45.000049;
    const auto large_error = export_gftp(input);
    require(!large_error.ok && large_error.diagnostics.front().code == "TARGET_PRECISION_LIMIT",
            "四位小数角度量化在长焊盘上放大的误差必须明确报告");
  }
}
void tiny_center_differences_share_the_total_error_budget() {
  auto input = project(records());
  auto& footprint = input.footprints.front();
  auto& stack = footprint.pad_stacks.front();
  footprint.pads.front().at = {3.00004949, 4.00004949, 0};
  stack.layer_shapes[1].offset.x += 0.0009;
  require(export_gftp(input).ok, "微小中心差须按总误差判定，不能被1e-9先验误拒绝");
  stack.layer_shapes[1].offset.x += 0.0000997;
  const auto rejected = export_gftp(input);
  require(!rejected.ok && rejected.content.empty() &&
          rejected.diagnostics.front().code == "TARGET_PRECISION_LIMIT",
          "中心差与放置量化单独合格但累计超差时必须失败");
}
void placement_keeps_six_decimals_and_existing_angle_units() {
  auto input = project(records());
  auto& footprint = input.footprints.front();
  for (auto& layer : footprint.pad_stacks.front().layer_shapes) layer.offset = {};
  footprint.pads.front().at = {3.1234564, 4.1234564, 12.345678};
  const auto target = exported(input);
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3.123456, "六位放置X", 1e-12);
  close(number(at, 2), -4.123456, "六位放置Y", 1e-12);
  close(number(at, 3), 12.3457, "角度仍为四位", 1e-12);
  const auto& rectangle = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "rectangle");
  close(number(child(rectangle, "width")), 2000000, "制造整数单位保持", 0);
}
void distant_offsets_include_angle_quantization_error() {
  auto input = project(records());
  auto& footprint = input.footprints.front();
  for (auto& layer : footprint.pad_stacks.front().layer_shapes) layer.offset = {};
  footprint.pad_stacks.front().layer_shapes[1].offset = {50000, 0};
  footprint.pads.front().at = {0, 0, 0.000001};
  require(export_gftp(input).ok, "远端形状中心误差未超总预算时应允许输出");
  footprint.pads.front().at.rotation = 0.0000012;
  const auto rejected = export_gftp(input);
  require(!rejected.ok && rejected.content.empty() &&
          rejected.diagnostics.front().code == "TARGET_PRECISION_LIMIT",
          "放置角量化在远端独立偏移上放大的中心误差不能忽略");
}
void native_chamfer_and_exact_round_caps() {
  auto source = records();
  auto& rectangle = source.rectangles.front();
  for (const auto value : {-1.0, std::numeric_limits<double>::quiet_NaN()}) {
    auto invalid = source;
    invalid.rectangles.front().chamfer_x = value;
    std::vector<FootprintDiagnostic> errors;
    footprint_package_from_disa_records(invalid, errors);
    require(std::any_of(errors.begin(), errors.end(), [](const auto& error) { return error.severity == "blocking"; }),
            "直接Record的未激活倒角尺寸也必须合法");
  }
  rectangle.corners.fill(DisaRectangleCorner::LineSegment);
  rectangle.chamfer_x = rectangle.chamfer_y = 0.2;
  const auto input = project(source);
  const auto target = exported(input);
  const auto& cut = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "chamferedrect");
  close(number(child(cut, "radius")), 200000, "切角沿边截量", 0);
  for (const auto* corner : {"tl", "tr", "bl", "br"})
    require(child(cut, corner).items.at(1).value == "true", "四角原生切角标记不可丢失");
  for (const auto radius : {-0.1, 0.00000049, 0.6, std::numeric_limits<double>::quiet_NaN()}) {
    auto invalid = input;
    invalid.footprints.front().pad_stacks.front().layer_shapes.front().chamfer_radius = radius;
    require(!export_gftp(invalid).ok, "直接IR也须校验原生切角参数及量化拓扑");
  }
  rectangle.corners.fill(DisaRectangleCorner::Elliptic);
  rectangle.chamfer_x = rectangle.chamfer_y = 0.5;
  const auto oval = exported(project(source));
  (void)child(child(child(child(oval, "gpadstack"), "design_layer"), "regularpad"), "oval");
  rectangle.width = rectangle.height = 1;
  const auto circle = exported(project(source));
  (void)child(child(child(child(circle, "gpadstack"), "design_layer"), "regularpad"), "circle");
  rectangle.chamfer_x = rectangle.chamfer_y = 0.49;
  std::vector<FootprintDiagnostic> diagnostics;
  const auto approximated = footprint_package_from_disa_records(source, diagnostics);
  require(export_gftp(approximated).ok && std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
    return d.severity == "warning" && d.code == "FOOTPRINT_PAD_APPROXIMATED";
  }), "5μm内常规圆角焊盘可近似为原生圆并明确告警");
  rectangle.chamfer_x = rectangle.chamfer_y = 0.48;
  diagnostics.clear();
  footprint_package_from_disa_records(source, diagnostics);
  require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
    return d.code == "TARGET_SEMANTICS_UNCONFIRMED";
  }), "超出5μm的圆角焊盘仍须拒绝");
}
}  // namespace
int main() {
  try {
    common_center_rotates_once();
    local_rotation_is_part_of_native_pad_frame();
    circular_drill_uses_the_shared_center_and_plating();
    implicit_layers_keep_the_source_center_with_an_offset_drill();
    straight_stroke_becomes_native_oval();
    orthogonal_shapes_share_native_axes_without_losing_dimensions();
    independent_offsets_follow_the_shared_rotated_frame();
    direct_ir_cannot_emit_invalid_manufacturing_values();
    angle_quantization_has_a_combined_global_error_budget();
    tiny_center_differences_share_the_total_error_budget();
    placement_keeps_six_decimals_and_existing_angle_units();
    distant_offsets_include_angle_quantization_error();
    native_chamfer_and_exact_round_caps();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
