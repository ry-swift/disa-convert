#include "footprint_pad_layers.hpp"

#include <unordered_map>

namespace disa_converter::detail {
std::optional<std::vector<DisaLayerPadShapeRecord>> merge_disa_pad_layer_roles(
    const DisaPadStackRecord& stack, std::vector<FootprintDiagnostic>& diagnostics) {
  std::vector<DisaLayerPadShapeRecord> merged;
  std::unordered_map<std::string, std::size_t> layers;
  for (std::size_t index = 0; index < stack.layer_pad_shapes.size(); ++index) {
    const auto& source = stack.layer_pad_shapes[index];
    const auto [found, inserted] = layers.emplace(source.layer, merged.size());
    if (inserted) {
      merged.push_back(source);
      continue;
    }
    auto& target = merged[found->second];
    // 同层角色可分条声明；不同来源的同角色不能凭几何相似或出现顺序覆盖。
    const auto merge_role = [&](std::string& destination, const std::string& reference,
                                const char* role) {
      if (reference.empty()) return true;
      if (!destination.empty() && destination != reference) {
        diagnostics.push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED",
            "同层焊盘角色存在不同引用: " + source.layer + "/" + role + " (" + destination +
                " 与 " + reference + ")",
            "$.PadStack." + stack.id + ".LayerPadShape[" + std::to_string(index) + "]." + role});
        return false;
      }
      destination = reference;
      return true;
    };
    if (!merge_role(target.regular_pad, source.regular_pad, "RegularPad") ||
        !merge_role(target.thermal_pad, source.thermal_pad, "ThermalPad") ||
        !merge_role(target.anti_pad, source.anti_pad, "AntiPad")) return std::nullopt;
  }
  return merged;
}
}  // namespace disa_converter::detail
