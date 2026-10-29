#include "disa_compatibility.hpp"
#include <cmath>

namespace disa_converter::detail {
bool hidden_zero_size_text(const DisaXmlDocument& doc, std::size_t node,
                           std::span<const std::string> names) {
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
                                std::span<const std::string> names) {
  if (disa_xml_number(doc, node, "Width", names) != 0.0 ||
      disa_xml_number(doc, node, "Height", names) != 0.0) return false;
  for (const auto field : {"ChamferUL", "ChamferUR", "ChamferLL", "ChamferLR"})
    if (!disa_xml_children(doc, node, field, names).empty()) return false;
  return true;
}

double compatible_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                    std::string_view field, std::span<const std::string> names) {
  const double value = disa_xml_number(doc, node, field, names).value_or(0);
  // 零尺寸、没有任何角类型的占位矩形不使用倒角；实际铜/孔尺寸仍由用途校验。
  return std::isfinite(value) && value < 0 && inactive_rectangle_chamfer(doc, node, names) ? 0 : value;
}
}
