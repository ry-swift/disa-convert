#include "disa_compatibility.hpp"
#include "disa_standard.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace disa_converter::detail {
namespace {
std::string trimmed(std::string value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  return first == value.npos ? "" : value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}
std::string reference_text(const DisaXmlDocument& doc, std::size_t field) {
  std::string value;
  for (const auto child : doc.nodes[field].children)
    if (doc.nodes[child].type == DisaXmlNodeType::Text || doc.nodes[child].type == DisaXmlNodeType::CData)
      value += doc.nodes[child].text;
  return trimmed(std::move(value));
}
}

std::unordered_set<std::size_t> footprint_circle_curve_wrappers(
    const DisaXmlDocument& doc, ArrayView<std::string> names) {
  if (!doc.root_index) return {};
  const auto type = [&](std::size_t node) -> const std::string& {
    return names.empty() ? doc.nodes[node].name : names[node];
  };
  std::unordered_map<std::string, std::size_t> ids;
  for (const auto node : doc.nodes[*doc.root_index].children) {
    const auto id = trimmed(disa_xml_text(doc, node, "ID", names).value_or(""));
    if (!id.empty() && !ids.emplace(id, node).second) return {};
  }
  struct Usage { std::size_t node; bool referenced = false, lines_only = true; };
  std::unordered_map<std::string, Usage> candidates;
  for (const auto& [id, node] : ids) {
    if (type(node) != "Polycurve2D") continue;
    const auto refs = disa_xml_children(doc, node, "Curve", names);
    if (refs.size() != 1) continue;
    const auto circle = ids.find(reference_text(doc, refs.front()));
    if (circle != ids.end() && type(circle->second) == "Circle2D") candidates.emplace(id, Usage{node});
  }
  if (candidates.empty()) return {};
  const auto schema = standard_fields();
  // 只追踪已声明的 IDREF；业务字符串碰巧等于 ID 不构成引用，未活动的其它消费者也不能放行。
  for (std::size_t parent = 0; parent < doc.nodes.size(); ++parent) {
    if (doc.nodes[parent].type != DisaXmlNodeType::Element) continue;
    for (const auto field : doc.nodes[parent].children) {
      if (doc.nodes[field].type != DisaXmlNodeType::Element) continue;
      const auto definition = std::find_if(schema.begin(), schema.end(), [&](const auto& item) {
        return item.owner == type(parent) && item.name == type(field) && item.type == "xs:IDREF";
      });
      if (definition == schema.end()) continue;
      const auto found = candidates.find(reference_text(doc, field));
      if (found == candidates.end()) continue;
      found->second.referenced = true;
      found->second.lines_only &= type(parent) == "FootprintLine" && type(field) == "Shape";
    }
  }
  std::unordered_set<std::size_t> result;
  for (const auto& [id, usage] : candidates) {
    (void)id;
    if (usage.referenced && usage.lines_only) result.insert(usage.node);
  }
  return result;
}

bool legacy_footprint_color_field(bool footprint, std::string_view owner, std::string_view field) {
  return footprint && owner == "FootprintAttribute" && field == "FillColor";
}

bool opaque_black_rgba(std::string_view value) {
  return value.size() == 8 && value.substr(0, 6) == "000000" &&
      (value[6] == 'F' || value[6] == 'f') && (value[7] == 'F' || value[7] == 'f');
}

bool hidden_zero_size_text(const DisaXmlDocument& doc, std::size_t node,
                           ArrayView<std::string> names) {
  if (disa_xml_number(doc, node, "FontSize", names) != 0.0) return false;
  const auto id = disa_xml_text(doc, node, "ID", names);
  if (!id || id->empty()) return false;
  bool referenced = false;
  for (std::size_t parent = 0; parent < doc.nodes.size(); ++parent) {
    if (disa_xml_text(doc, parent, "Text", names) != id) continue;
    referenced = true;
    const auto& type = names.empty() ? doc.nodes[parent].name : names[parent];
    // 全部消费者必须显式隐藏键和值；一个可见引用就不能采用占位规则。
    const auto hidden = [&](std::string_view field) {
      const auto value = disa_xml_text(doc, parent, field, names);
      return value == "false" || value == "0";
    };
    if ((type != "FootprintAttribute" && type != "SymbolAttribute") ||
        !hidden("KeyVisible") || !hidden("ValueVisible")) return false;
  }
  return referenced;
}

bool inactive_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                ArrayView<std::string> names) {
  if (disa_xml_number(doc, node, "Width", names) != 0.0 ||
      disa_xml_number(doc, node, "Height", names) != 0.0) return false;
  for (const auto field : {"ChamferUL", "ChamferUR", "ChamferLL", "ChamferLR"})
    if (!disa_xml_children(doc, node, field, names).empty()) return false;
  return true;
}

double compatible_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                    std::string_view field, ArrayView<std::string> names) {
  const double value = disa_xml_number(doc, node, field, names).value_or(0);
  // 零尺寸、没有任何角类型的占位矩形不使用倒角；实际铜/孔尺寸仍由用途校验。
  return std::isfinite(value) && value < 0 && inactive_rectangle_chamfer(doc, node, names) ? 0 : value;
}
}
