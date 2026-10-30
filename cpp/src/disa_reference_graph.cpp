#include "disa_standard.hpp"
#include "disa_converter/string_utils.hpp"
#include <algorithm>
#include <functional>
#include <unordered_map>

namespace disa_converter::detail {
std::vector<DisaXmlDiagnostic> validate_standard_cycles(const DisaXmlDocument& doc, std::string_view root_type) {
  if (!doc.root_index) return {};
  std::unordered_map<std::string, std::size_t> ids;
  std::vector<std::size_t> roots;
  for (auto node : doc.nodes[*doc.root_index].children) {
    if (doc.nodes[node].type != DisaXmlNodeType::Element) continue;
    if (auto id = disa_xml_text(doc, node, "ID")) ids.emplace(*id, node);
    if (doc.nodes[node].name == root_type) roots.push_back(node);
  }
  const auto schema = standard_fields();
  std::unordered_map<std::size_t, std::vector<std::size_t>> edges;
  std::function<void(std::size_t, std::size_t, std::string_view)> collect = [&](auto object, auto node, auto owner) {
    for (const auto field : doc.nodes[node].children) {
      if (doc.nodes[field].type != DisaXmlNodeType::Element) continue;
      const auto definition = std::find_if(schema.begin(), schema.end(), [&](const auto& f) {
        return f.owner == owner && f.name == doc.nodes[field].name;
      });
      if (definition == schema.end()) continue;
      if (definition->type == "xs:IDREF") {
        // 重复引用字段逐个取值，不能每次读取同名字段的第一项。
        std::string text;
        for (auto child : doc.nodes[field].children)
          if (doc.nodes[child].type == DisaXmlNodeType::Text || doc.nodes[child].type == DisaXmlNodeType::CData)
            text += doc.nodes[child].text;
        if (auto target = ids.find(text); target != ids.end()) edges[object].push_back(target->second);
      } else if (!starts_with(definition->type, "xs:")) collect(object, field, definition->type);
    }
  };
  for (const auto& [id, node] : ids) { (void)id; collect(node, node, doc.nodes[node].name); }
  std::unordered_map<std::size_t, unsigned> colors;
  std::vector<DisaXmlDiagnostic> result;
  struct Frame { std::size_t node, next; };
  for (auto root : roots) {
    if (colors[root]) continue;
    std::vector<Frame> stack{{root, 0}};
    colors[root] = 1;
    while (!stack.empty()) {
      auto& frame = stack.back();
      if (frame.next == edges[frame.node].size()) { colors[frame.node] = 2; stack.pop_back(); continue; }
      const auto target = edges[frame.node][frame.next++];
      if (colors[target] == 1) {
        result.push_back({"blocking", "CYCLIC_DISA_REFERENCE", "标准对象引用构成循环: " +
            disa_xml_text(doc, target, "ID").value_or("?"), doc.nodes[target].path});
        return result;
      }
      if (colors[target] == 0) { colors[target] = 1; stack.push_back({target, 0}); }
    }
  }
  return result;
}
}  // namespace disa_converter::detail
