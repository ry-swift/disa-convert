#include "disa_converter/footprint.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace disa_converter;
namespace {
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
FootprintPackageIR sample() {
  FootprintIR footprint;
  footprint.id = "f";
  footprint.name = "approximated-pad";
  FootprintPadStackLayerIR layer{};
  layer.layer = "F.Cu"; layer.size = {0.59, 2.18}; layer.shape = "oval";
  layer.approximation_error_mm = 0.005 * (std::sqrt(2.0) - 1);
  FootprintPadStackIR stack{};
  stack.id = "s"; stack.name = "s"; stack.type = "smd"; stack.size = {0.59, 2.18};
  stack.shape = "oval"; stack.layers = {"F.Cu"}; stack.layer_shapes = {layer};
  footprint.pad_stacks.push_back(std::move(stack));
  FootprintPadIR pad{};
  pad.id = "p"; pad.number = "1"; pad.pad_stack = "s"; pad.type = "smd";
  pad.at = {3, 4, 90}; pad.size = {0.59, 2.18}; pad.shape = "oval"; pad.layers = {"F.Cu"};
  footprint.pads.push_back(std::move(pad));
  return {{footprint}};
}
template <class Edit> void rejects(Edit edit) {
  auto input = sample();
  edit(input.footprints.front());
  const auto result = export_gftp(input);
  require(!result.ok && result.content.empty() && !result.diagnostics.empty(), "非法近似IR须拒绝且不得留下半成品");
}
void combined_budget() {
  auto input = sample();
  auto& footprint = input.footprints.front();
  auto& layer = footprint.pad_stacks.front().layer_shapes.front();
  layer.approximation_error_mm = 0.005;
  require(export_gftp(input).ok, "无量化误差时允许5μm边界");
  footprint.pads.front().at.x += 0.00000049;
  const auto excess = export_gftp(input);
  require(!excess.ok && excess.content.empty() && excess.diagnostics.front().code == "TARGET_PRECISION_LIMIT",
          "形状偏差与位置量化须共享5μm而非分别放行");
  layer.approximation_error_mm = 0.004999;
  require(export_gftp(input).ok, "总误差界内应成功");
  footprint.pads.front().at.rotation = 90.000049;
  layer.size = {10000, 2.18};
  require(!export_gftp(input).ok, "近似对象仍须计入放置角误差");
  layer.approximation_error_mm = 0;
  require(!export_gftp(input).ok, "精确对象仍须维持原1μm预算");
}
}
int main() {
  try {
    require(export_gftp(sample()).ok, "已确认近似应输出原生oval");
    for (const auto invalid : {-0.1, 0.005001, std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()})
      rejects([&](auto& f) { f.pad_stacks[0].layer_shapes[0].approximation_error_mm = invalid; });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].shape = "rect"; });
    for (const bool thermal : {true, false})
      rejects([&](auto& f) {
        const auto& layer = f.pad_stacks[0].layer_shapes[0];
        FootprintPadShapeIR negative{};
        negative.size = layer.size; negative.shape = "oval"; negative.approximation_error_mm = 0.001;
        if (thermal) f.pad_stacks[0].layer_shapes[0].thermal_pad = negative;
        else f.pad_stacks[0].layer_shapes[0].anti_pad = negative;
      });
    combined_budget();
    std::cout << "pad approximation IR guards passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
