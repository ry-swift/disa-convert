#include "disa_converter/footprint.hpp"

#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace {

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

disa_converter::FootprintPackageIR package_with_stack(bool plated, std::string shape = "rect") {
  disa_converter::FootprintIR footprint;
  footprint.id = "f1";
  footprint.name = "minimal";
  footprint.value = "minimal";
  footprint.reference = "U1";
  disa_converter::FootprintPadStackIR stack{};
  stack.id = "s1"; stack.name = "s1";
  stack.type = plated ? "through-pin" : "np_thru_hole";
  stack.size = {1.5, 1.5}; stack.shape = std::move(shape);
  stack.drill_size = disa_converter::Point2D{0.8, 0.8}; stack.drill_plated = plated;
  stack.layers = {"*.Cu", "*.Mask"};
  footprint.pad_stacks.push_back(std::move(stack));
  disa_converter::FootprintPadIR pad{};
  pad.id = "p1"; pad.number = "1"; pad.pad_stack = "s1";
  pad.type = plated ? "thru_hole" : "np_thru_hole";
  pad.size = {1.5, 1.5}; pad.shape = "rect";
  pad.drill_size = disa_converter::Point2D{0.8, 0.8}; pad.layers = {"*.Cu", "*.Mask"};
  footprint.pads.push_back(std::move(pad));
  return {{std::move(footprint)}};
}

void exports_valid_stack_and_blocks_unsafe_stacks() {
  const auto valid = disa_converter::export_gftp(package_with_stack(true));
  require(valid.ok && valid.content.find("(gpadstack") != std::string::npos,
          "Expected valid through stack export.");

  const auto unplated = disa_converter::export_gftp(package_with_stack(false));
  require(unplated.ok && unplated.content.find("(plating 1)") != std::string::npos,
          "Expected unplated drill export.");

  const auto unsupported = disa_converter::export_gftp(package_with_stack(true, "custom"));
  require(!unsupported.ok && unsupported.diagnostics.front().code == "UNSUPPORTED_GFTP_PADSTACK",
          "Expected unsupported shape guard.");
}

void blocks_invalid_holes_and_missing_slot_drills() {
  const auto rejected = [](const disa_converter::FootprintPackageIR& package, const std::string& message) {
    const auto output = disa_converter::export_gftp(package);
    require(!output.ok && output.content.empty(), message);
  };
  auto package = package_with_stack(true);
  auto& stack = package.footprints.front().pad_stacks.front();
  stack.type = "slot";
  stack.drill_size.reset();
  rejected(package, "slot栈缺少孔几何时必须拒绝");
  stack.drill_size = disa_converter::Point2D{0.4, 0.6};
  rejected(package, "圆孔不等径不能忽略第二轴尺寸");
  stack.drill_shape = disa_converter::FootprintDrillShape::Rectangle;
  require(disa_converter::export_gftp(package).ok, "合法矩形孔应通过制造守卫");
  for (const double value : {0.0, -0.1, 0.00000049, std::numeric_limits<double>::infinity(),
                             std::numeric_limits<double>::quiet_NaN()}) {
    stack.drill_size->x = value;
    rejected(package, "矩形孔有限正制造尺寸约束不得放松");
  }
  stack.drill_size->x = 0.4;
  stack.drill_rotation = std::numeric_limits<double>::quiet_NaN();
  rejected(package, "非有限孔角度必须拒绝");
  stack.drill_rotation = 0;
  stack.drill_shape = static_cast<disa_converter::FootprintDrillShape>(99);
  rejected(package, "未知内部孔型不得落入默认圆孔分支");
}

void guards_independent_thermal_contours() {
  auto package = package_with_stack(true);
  auto& stack = package.footprints.front().pad_stacks.front();
  stack.layers = {"F.Cu"};
  disa_converter::FootprintPadStackLayerIR layer{};
  layer.layer = "F.Cu"; layer.size = {1.5, 1.5};
  disa_converter::FootprintPadShapeIR thermal{};
  thermal.shape = "custom"; thermal.source_id = "t"; thermal.size = {4, 0.5};
  thermal.contours = {{{-2, -.25}, {-1, -.25}, {-1, .25}, {-2, .25}, {-2, -.25}},
                      {{1, -.25}, {2, -.25}, {2, .25}, {1, .25}, {1, -.25}}};
  layer.thermal_pad = thermal;
  stack.layer_shapes = {layer};
  require(disa_converter::export_gftp(package).ok, "热隔离的独立闭环应完整导出");
  const auto rejects = [&](const auto& mutate) {
    auto bad = package;
    mutate(bad.footprints.front().pad_stacks.front().layer_shapes.front());
    const auto result = disa_converter::export_gftp(bad);
    require(!result.ok && result.content.empty(), "错误热隔离轮廓不得发布制造产物");
  };
  rejects([](auto& value) { value.thermal_pad->contours[1] = value.thermal_pad->contours[0]; });
  rejects([](auto& value) { value.thermal_pad->contours[0].pop_back(); });
  rejects([](auto& value) { value.thermal_pad->contours[0][1].x = std::numeric_limits<double>::infinity(); });
  rejects([](auto& value) { value.thermal_pad->approximation_error_mm = .001; });
  rejects([](auto& value) { value.anti_pad = value.thermal_pad; value.thermal_pad.reset(); });
  rejects([](auto& value) { value.contours = value.thermal_pad->contours; });
  rejects([](auto& value) { value.regular_present = false; value.thermal_pad.reset(); });
}

}  // namespace

int main() {
  try {
    exports_valid_stack_and_blocks_unsafe_stacks();
    blocks_invalid_holes_and_missing_slot_drills();
    guards_independent_thermal_contours();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
