#pragma once

#include "disa_xml_document.hpp"
#include <utility>

namespace disa_converter::detail {

inline constexpr std::string_view kFootprintHeightProperty = "PACKAGE_HEIGHT_MAX";

struct DisaFootprintProps {
  std::optional<std::string> package_height_max;
  std::vector<DisaXmlDiagnostic> diagnostics;
};

inline DisaFootprintProps read_footprint_props(const DisaXmlDocument& doc, std::size_t footprint,
                                              ArrayView<std::string> names = {}) {
  DisaFootprintProps result;
  const auto containers = disa_xml_children(doc, footprint, "props", names);
  if (containers.empty()) return result;
  const auto fail = [&](std::string code, std::string message, std::size_t node) {
    result.diagnostics.push_back({"blocking", std::move(code), std::move(message), doc.nodes[node].path});
  };
  if (containers.size() != 1) {
    fail("INVALID_DISA_CARDINALITY", "Footprint/props 只能出现一次", containers.front());
    return result;
  }
  const auto container = containers.front();
  const auto attributes_allowed = [&](std::size_t node) {
    for (const auto& attribute : doc.nodes[node].attributes)
      if (attribute.name != "xmlns" && attribute.name.compare(0, 6, "xmlns:") != 0) return false;
    return true;
  };
  if (!attributes_allowed(container)) {
    fail("UNSUPPORTED_DISA_FIELD", "Footprint/props 不接受额外 XML 属性", container);
    return result;
  }
  std::optional<std::size_t> value_node;
  for (const auto child : doc.nodes[container].children) {
    const auto& node = doc.nodes[child];
    if (node.type == DisaXmlNodeType::Text || node.type == DisaXmlNodeType::CData) {
      if (node.text.find_first_not_of(" \r\n\t") != node.text.npos) {
        fail("INVALID_DISA_SCALAR", "Footprint/props 不接受字段之外的文本", child);
        return result;
      }
      continue;
    }
    if (node.type != DisaXmlNodeType::Element) continue;
    const auto& name = names.empty() ? node.name : names[child];
    if (name != kFootprintHeightProperty) {
      fail("UNSUPPORTED_DISA_FIELD", "Footprint/props 仅兼容 PACKAGE_HEIGHT_MAX", child);
      return result;
    }
    if (value_node) {
      fail("INVALID_DISA_CARDINALITY", "PACKAGE_HEIGHT_MAX 只能出现一次", child);
      return result;
    }
    value_node = child;
    if (!attributes_allowed(child)) {
      fail("UNSUPPORTED_DISA_FIELD", "PACKAGE_HEIGHT_MAX 不接受额外 XML 属性", child);
      return result;
    }
    for (const auto nested : node.children)
      if (doc.nodes[nested].type == DisaXmlNodeType::Element) {
        fail("INVALID_DISA_SCALAR", "PACKAGE_HEIGHT_MAX 必须是字符串标量", nested);
        return result;
      }
  }
  if (!value_node) {
    fail("INVALID_DISA_CARDINALITY", "Footprint/props 必须含一个 PACKAGE_HEIGHT_MAX", container);
    return result;
  }
  // 私有高度字段没有已证实的标准数值含义；只保留XML解码后的字符串，不换单位或生成几何。
  result.package_height_max = disa_xml_text(doc, container, kFootprintHeightProperty, names).value_or("");
  result.diagnostics.push_back({"warning", "FOOTPRINT_PROPERTY_COMPATIBILITY",
      "私有 PACKAGE_HEIGHT_MAX 按原字符串保存为业务属性，不换单位或解释为高度几何", doc.nodes[*value_node].path});
  return result;
}

}  // namespace disa_converter::detail
