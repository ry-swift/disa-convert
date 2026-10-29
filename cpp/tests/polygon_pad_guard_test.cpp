#include "disa_converter/footprint.hpp"
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace disa_converter;
namespace {
FootprintPackageIR sample() {
  FootprintIR footprint;
  footprint.id = "f";
  footprint.name = "polygon-guard";
  footprint.pad_stacks.push_back({.id = "s", .name = "s", .type = "smd", .size = {2, 2},
      .shape = "custom", .layers = {"F.Cu"},
      .layer_shapes = {{.layer = "F.Cu", .size = {2, 2}, .shape = "custom",
          .outline = {{0, 0}, {2, 0}, {1, 1}, {2, 2}, {0, 2}, {0, 0}}}}});
  footprint.pads.push_back({.id = "p", .number = "1", .pad_stack = "s", .type = "smd",
      .at = {3, 4, 20}, .size = {2, 2}, .shape = "custom", .layers = {"F.Cu"}});
  return {.footprints = {footprint}};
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
      f.pad_stacks[0].layer_shapes[0].anti_pad = FootprintPadShapeIR{
          .size = {2, 2}, .shape = "custom", .outline = {{0, 0}, {2, 0}, {0, 2}, {0, 0}}};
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
