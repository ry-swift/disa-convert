#include "disa_converter/footprint.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace disa_converter;
namespace {
FootprintPackageIR sample() {
  FootprintIR footprint;
  footprint.id = "f";
  footprint.name = "polygon-guard";
  FootprintPadStackLayerIR layer{};
  layer.layer = "F.Cu"; layer.size = {2, 2}; layer.shape = "custom";
  layer.outline = {{0, 0}, {2, 0}, {1, 1}, {2, 2}, {0, 2}, {0, 0}};
  FootprintPadStackIR stack{};
  stack.id = "s"; stack.name = "s"; stack.type = "smd"; stack.size = {2, 2};
  stack.shape = "custom"; stack.layers = {"F.Cu"}; stack.layer_shapes = {layer};
  footprint.pad_stacks.push_back(std::move(stack));
  FootprintPadIR pad{};
  pad.id = "p"; pad.number = "1"; pad.pad_stack = "s"; pad.type = "smd";
  pad.at = {3, 4, 20}; pad.size = {2, 2}; pad.shape = "custom"; pad.layers = {"F.Cu"};
  footprint.pads.push_back(std::move(pad));
  return {{footprint}};
}
template <class Edit> void rejects(Edit edit) {
  auto input = sample();
  edit(input.footprints.front());
  const auto result = export_gftp(input);
  if (result.ok || !result.content.empty() || result.diagnostics.empty())
    throw std::runtime_error("非法多边形IR不能导出成功或留下残缺产物");
}
}
int main() {
  try {
    const auto good = export_gftp(sample());
    if (!good.ok || good.content.find("(custom") == std::string::npos ||
        good.content.find("(gr_line") == std::string::npos)
      throw std::runtime_error("实心凹多边形必须成为原生custom");
    auto sampled = sample();
    sampled.footprints[0].pad_stacks[0].layer_shapes[0].approximation_error_mm = 0.0009;
    if (!export_gftp(sampled).ok)
      throw std::runtime_error("有界轮廓采样必须保留量化余量后允许导出");
    for (const double error : {-0.0001, 0.000900001, std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()})
      rejects([&](auto& f) { f.pad_stacks[0].layer_shapes[0].approximation_error_mm = error; });
    auto offset = sample();
    auto& offset_footprint = offset.footprints[0];
    for (auto& point : offset_footprint.pad_stacks[0].layer_shapes[0].outline) point.x += 500;
    offset_footprint.pads[0].at.rotation = 20.000049;
    if (!export_gftp(offset).ok)
      throw std::runtime_error("未叠加采样误差时此角度量化仍在1μm内");
    offset_footprint.pad_stacks[0].layer_shapes[0].approximation_error_mm = 0.0009;
    // 采样和远端轮廓的角度舍入各自合格，合计超预算仍必须拒绝。
    if (export_gftp(offset).ok)
      throw std::runtime_error("自定义焊盘不得遗漏采样与角度量化的合计误差");
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].outline.clear(); });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].outline.back() = {1, 0}; });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].outline[2] = {1, 3}; });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].outline[1] = {0.0000001, 0}; });
    rejects([](auto& f) {
      auto& layer = f.pad_stacks[0].layer_shapes[0];
      layer.offset = {0.0000005, 0};
      layer.outline = {{0.00000045, 0}, {0.00000055, 0}, {2, 2}, {0, 2}, {0.00000045, 0}};
    });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].outline[1].x = std::numeric_limits<double>::infinity(); });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].rotation = 0.2; });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes[0].shape = "rect"; });
    rejects([](auto& f) { f.pad_stacks[0].layer_shapes.clear(); });
    rejects([](auto& f) { f.pad_stacks.clear(); });
    rejects([](auto& f) {
      FootprintPadShapeIR anti{};
      anti.size = {2, 2}; anti.shape = "custom"; anti.outline = {{0, 0}, {2, 0}, {0, 2}, {0, 0}};
      f.pad_stacks[0].layer_shapes[0].anti_pad = std::move(anti);
    });
    rejects([](auto& f) {
      // 源轮廓远离栈锚点时，放置角量化可能放大到超出制造误差合同。
      for (auto& p : f.pad_stacks[0].layer_shapes[0].outline) p.x += 100000;
      f.pads[0].at.rotation = 20.000049;
    });
    std::cout << "polygon pad IR guards passed\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
