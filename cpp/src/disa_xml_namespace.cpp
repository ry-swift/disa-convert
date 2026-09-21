#include "disa_standard.hpp"
#include <functional>
#include <unordered_map>

namespace disa_converter::detail {
void normalize_disa_namespace(DisaXmlDocument& doc) {
  if (!doc.root_index) return;
  constexpr std::string_view expected = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
  using Bindings = std::unordered_map<std::string, std::string>;
  std::function<void(std::size_t, Bindings)> visit = [&](std::size_t index, Bindings bindings) {
    auto& node = doc.nodes[index];
    if (node.type != DisaXmlNodeType::Element) return;
    for (const auto& attr : node.attributes) {
      if (attr.name == "xmlns") bindings[""] = attr.value;
      else if (attr.name.starts_with("xmlns:")) bindings[attr.name.substr(6)] = attr.value;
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
