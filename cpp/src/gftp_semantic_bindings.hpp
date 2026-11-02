#pragma once

#include "disa_semantic_properties.hpp"
#include "disa_converter/footprint.hpp"

#include <algorithm>
#include <utility>

namespace disa_converter::detail {
inline std::string_view gftp_node_head(const SExprNode& node) {
  return node.is_atom() || node.items.empty() ? std::string_view{} : node.items.front().value;
}

inline const SExprNode* gftp_named_child(const SExprNode& node, std::string_view name) {
  const auto match = std::find_if(node.items.begin(), node.items.end(),
      [&](const auto& child) { return gftp_node_head(child) == name; });
  return match == node.items.end() ? nullptr : &*match;
}

inline std::string_view gftp_child_value(const SExprNode& node, std::string_view name) {
  const auto* child = gftp_named_child(node, name);
  return child && child->items.size() > 1 ? child->items[1].value : std::string_view{};
}

inline void gftp_bind(std::vector<SemanticBinding>& bindings, std::string type,
                      const std::string& id, std::string path) {
  if (!id.empty()) bindings.push_back({std::move(type), id, std::move(path)});
}

inline void bind_gftp_pad_shapes(std::vector<SemanticBinding>& bindings, const SExprNode& node,
                                 const FootprintPadStackIR& stack, const std::string& path) {
  for (std::size_t index = 0; index < node.items.size(); ++index) {
    const auto& item = node.items[index];
    const auto head = gftp_node_head(item);
    std::string_view layer;
    if (head == "design_layer") {
      const auto name = gftp_child_value(item, "name");
      layer = name == "BEGIN LAYER" ? "F.Cu" : name == "END LAYER" ? "B.Cu" : "*.Cu";
    } else if (head == "mask_layer") {
      const auto type = gftp_child_value(item, "type");
      if (type == "mask_solder_top") layer = "F.Mask";
      else if (type == "mask_solder_bottom") layer = "B.Mask";
      else if (type == "mask_past_top") layer = "F.Paste";
      else if (type == "mask_past_bottom") layer = "B.Paste";
    }
    if (layer.empty()) continue;
    auto source = std::find_if(stack.layer_shapes.begin(), stack.layer_shapes.end(),
        [&](const auto& candidate) { return candidate.layer == layer; });
    if (source == stack.layer_shapes.end()) {
      // 导出器补全缺失层时继承首个铜层，绑定也沿用该实际来源，不按名称猜源对象。
      source = std::find_if(stack.layer_shapes.begin(), stack.layer_shapes.end(), [](const auto& candidate) {
        return candidate.layer == "F.Cu" || candidate.layer == "B.Cu" || candidate.layer == "*.Cu";
      });
    }
    if (source == stack.layer_shapes.end()) continue;
    const auto layer_path = path + "/" + std::to_string(index);
    if (head == "mask_layer") {
      if (source->regular_present && item.items.size() > 2)
        gftp_bind(bindings, "PadShape", source->regular_source_id, layer_path + "/2");
      continue;
    }
    for (std::size_t role = 0; role < item.items.size(); ++role) {
      const auto role_name = gftp_node_head(item.items[role]);
      const auto role_path = layer_path + "/" + std::to_string(role);
      if (role_name == "regularpad" && source->regular_present)
        gftp_bind(bindings, "PadShape", source->regular_source_id, role_path);
      else if (role_name == "theramlpad" && source->thermal_pad)
        gftp_bind(bindings, "PadShape", source->thermal_pad->source_id, role_path);
      else if (role_name == "antipad" && source->anti_pad)
        gftp_bind(bindings, "PadShape", source->anti_pad->source_id, role_path);
    }
  }
}

inline std::vector<SemanticBinding> collect_gftp_semantic_bindings(
    const SExprNode& root, const FootprintIR& footprint,
    ArrayView<SemanticBinding> region_bindings = {}) {
  std::vector<SemanticBinding> bindings(region_bindings.begin(), region_bindings.end());
  const FootprintAttributeIR* reference = nullptr;
  const FootprintAttributeIR* value = nullptr;
  std::vector<const FootprintAttributeIR*> users;
  for (const auto& attribute : footprint.attributes) {
    if (attribute.key == "Designator") reference = &attribute;
    else if (attribute.key == "Name" || attribute.key == "value") value = &attribute;
  }
  for (const auto& attribute : footprint.attributes)
    if (attribute.key_visible || (&attribute != reference && &attribute != value)) users.push_back(&attribute);
  struct PropertyTarget { std::string key, value, path; };
  std::vector<PropertyTarget> properties;
  std::size_t line_index = 0, pad_index = 0, user_index = 0;
  // 只遍历已生成的原生节点；后续追加语义 property 不改变这里的零基 AST 路径。
  for (std::size_t index = 0; index < root.items.size(); ++index) {
    const auto& node = root.items[index];
    const auto head = gftp_node_head(node);
    const auto path = "$/" + std::to_string(index);
    if ((head == "fp_line" || head == "fp_circle") && line_index < footprint.lines.size()) {
      const auto& line = footprint.lines[line_index++];
      gftp_bind(bindings, "FootprintLine", line.source_id, path);
    } else if (head == "pad" && pad_index < footprint.pads.size()) {
      gftp_bind(bindings, "Pad", footprint.pads[pad_index++].id, path);
    } else if (head == "fp_text" && node.items.size() > 1) {
      const FootprintAttributeIR* attribute = nullptr;
      if (node.items[1].value == "reference") attribute = reference;
      else if (node.items[1].value == "value") attribute = value;
      else if (node.items[1].value == "user" && user_index < users.size()) attribute = users[user_index++];
      if (attribute) gftp_bind(bindings, attribute->source_type, attribute->id, path);
    } else if (head == "property" && node.items.size() > 2) {
      properties.push_back({node.items[1].value, node.items[2].value, path});
    } else if (head == "gpadstack") {
      const auto name = gftp_child_value(node, "name");
      const auto stack = std::find_if(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& item) {
        return (item.name.empty() ? item.id : item.name) == name;
      });
      if (stack != footprint.pad_stacks.end()) {
        gftp_bind(bindings, "PadStack", stack->id, path);
        bind_gftp_pad_shapes(bindings, node, *stack, path);
      }
    }
  }
  for (const auto& attribute : footprint.attributes) {
    const auto target = std::find_if(properties.begin(), properties.end(), [&](const auto& property) {
      return !attribute.key.empty() && property.key == attribute.key && property.value == attribute.value;
    });
    if (target != properties.end()) gftp_bind(bindings, attribute.source_type, attribute.id, target->path);
  }
  return bindings;
}
}  // namespace disa_converter::detail
