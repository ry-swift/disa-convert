#include "disa_converter/footprint.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace disa_converter;
namespace {
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
FootprintPackageIR sample() {
  FootprintIR footprint;
  footprint.id = "f";
  footprint.name = "approximated-pad";
  footprint.pad_stacks.push_back({.id = "s", .name = "s", .type = "smd", .size = {0.59, 2.18},
      .shape = "oval", .layers = {"F.Cu"}, .layer_shapes = {
          {.layer = "F.Cu", .size = {0.59, 2.18}, .shape = "oval",
           .approximation_error_mm = 0.005 * (std::sqrt(2.0) - 1)}}});
  footprint.pads.push_back({.id = "p", .number = "1", .pad_stack = "s", .type = "smd",
      .at = {3, 4, 90}, .size = {0.59, 2.18}, .shape = "oval", .layers = {"F.Cu"}});
  return {.footprints = {footprint}};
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
        FootprintPadShapeIR negative{.size = layer.size, .shape = "oval", .approximation_error_mm = 0.001};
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
