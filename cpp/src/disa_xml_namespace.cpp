#include "disa_standard.hpp"
#include "disa_converter/string_utils.hpp"
#include <functional>
#include <algorithm>
#include <unordered_map>

namespace disa_converter::detail {
void normalize_disa_identifiers(DisaXmlDocument& doc) {
  if (!doc.root_index) return;
  std::vector<std::pair<std::size_t, std::string>> pending;
  for (const auto node : doc.nodes[*doc.root_index].children)
    if (doc.nodes[node].type == DisaXmlNodeType::Element) pending.emplace_back(node, doc.nodes[node].name);
  const auto schema = standard_fields();
  while (!pending.empty()) {
    const auto current = std::move(pending.back());
    const auto node = current.first;
    const auto& owner = current.second;
    pending.pop_back();
    for (const auto child : doc.nodes[node].children) {
      if (doc.nodes[child].type != DisaXmlNodeType::Element) continue;
      const auto field = std::find_if(schema.begin(), schema.end(), [&](const auto& f) {
        return f.owner == owner && f.name == doc.nodes[child].name;
      });
      if (field == schema.end()) continue;
      if (field->type == "xs:ID" || field->type == "xs:IDREF") {
        std::string value;
        for (const auto text : doc.nodes[child].children)
          if (doc.nodes[text].type == DisaXmlNodeType::Text || doc.nodes[text].type == DisaXmlNodeType::CData)
            value += doc.nodes[text].text;
        const auto first = value.find_first_not_of(" \r\n\t");
        const auto normalized = first == value.npos ? std::string{} :
            value.substr(first, value.find_last_not_of(" \r\n\t") - first + 1);
        bool assigned = false;
        // 仅规范化身份token，不改业务Key/Value，也不靠文本恰好等于ID建立引用。
        for (const auto text : doc.nodes[child].children)
          if (doc.nodes[text].type == DisaXmlNodeType::Text || doc.nodes[text].type == DisaXmlNodeType::CData) {
            doc.nodes[text].text = assigned ? "" : normalized;
            assigned = true;
          }
      } else if (std::any_of(schema.begin(), schema.end(), [&](const auto& f) { return f.owner == field->type; }))
        pending.emplace_back(child, field->type);
    }
  }
}

void normalize_disa_namespace(DisaXmlDocument& doc) {
  if (!doc.root_index) return;
  constexpr std::string_view expected = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
  using Bindings = std::unordered_map<std::string, std::string>;
  std::function<void(std::size_t, Bindings)> visit = [&](std::size_t index, Bindings bindings) {
    auto& node = doc.nodes[index];
    if (node.type != DisaXmlNodeType::Element) return;
    for (const auto& attr : node.attributes) {
      if (attr.name == "xmlns") bindings[""] = attr.value;
      else if (starts_with(attr.name, "xmlns:")) bindings[attr.name.substr(6)] = attr.value;
      else
        doc.diagnostics.push_back({"blocking", "UNSUPPORTED_DISA_FIELD", "未声明的 XML 属性: " + attr.name, node.path});
    }
    const auto colon = node.name.find(':');
    const auto prefix = colon == std::string::npos ? "" : node.name.substr(0, colon);
    const auto uri = bindings.find(prefix);
    if (uri == bindings.end() || uri->second != expected) {
      doc.diagnostics.push_back({"blocking", "XML_NAMESPACE_MISMATCH", "DISA 元素命名空间 URI 不匹配", node.path});
      return;
    }
    if (colon != std::string::npos) node.name.erase(0, colon + 1);
    if (index == doc.root_index) {
      bool found = false;
      for (auto& attr : node.attributes) if (attr.name == "xmlns") { attr.value = expected; found = true; }
      if (!found) node.attributes.push_back({"xmlns", std::string(expected)});
    }
    for (const auto child : node.children) visit(child, bindings);
  };
  visit(*doc.root_index, {});
  rebuild_disa_xml_paths(doc);
}
}  // namespace disa_converter::detail
