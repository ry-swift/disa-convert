#include "disa_structure_semantics.hpp"

namespace disa_converter::detail {
namespace {
std::vector<std::string> values(const DisaXmlDocument& doc, std::size_t node, std::string_view field) {
  std::vector<std::string> result;
  for (const auto child : disa_xml_children(doc, node, field)) {
    std::string value;
    for (const auto text : doc.nodes[child].children)
      if (doc.nodes[text].type == DisaXmlNodeType::Text || doc.nodes[text].type == DisaXmlNodeType::CData)
        value += doc.nodes[text].text;
    result.push_back(std::move(value));
  }
  return result;
}
}

void read_structure_semantics(const DisaXmlDocument& doc, std::size_t node, SemanticObject& object) {
  if (object.source_type == "Symbol") {
    SemanticSymbolStructure structure{.homogeneous = disa_xml_bool(doc, node, "IsHomogeneous")};
    bool modes = false;
    for (const auto part : disa_xml_children(doc, node, "SubPart")) {
      structure.subparts.push_back({.name = disa_xml_text(doc, part, "Name").value_or("1"),
          .mode = disa_xml_text(doc, part, "Mode"), .shapes = values(doc, part, "Shapes")});
      modes = modes || structure.subparts.back().mode.has_value();
    }
    if (structure.homogeneous || modes) object.symbol_structure = std::move(structure);
    if (disa_xml_text(doc, node, "Purpose") == "NoneElectric") object.purpose = "NoneElectric";
  }
  if (object.source_type == "Footprint" && disa_xml_text(doc, node, "Purpose") == "Mechanical")
    object.purpose = "Mechanical";
  if (object.source_type == "Pin") object.pin_attributes = values(doc, node, "Attribute");
  if (object.source_type == "SymbolAttribute") {
    object.attribute_key = disa_xml_text(doc, node, "Key").value_or("");
    object.attribute_value = disa_xml_text(doc, node, "Value").value_or("");
    object.key_visible = disa_xml_bool(doc, node, "KeyVisible");
    object.value_visible = disa_xml_bool(doc, node, "ValueVisible");
  }
}

void emit_structure_semantics(const SemanticObject& object,
    const std::function<void(const std::string&, const std::string&)>& emit,
    const std::function<std::string(std::size_t)>& subpart_target) {
  if (object.symbol_structure) {
    const auto& structure = *object.symbol_structure;
    if (structure.homogeneous) emit("IsHomogeneous", *structure.homogeneous ? "true" : "false");
    emit("SubPart/Count", std::to_string(structure.subparts.size()));
    for (std::size_t i = 0; i < structure.subparts.size(); ++i) {
      const auto& part = structure.subparts[i];
      const auto prefix = "SubPart/" + std::to_string(i) + "/";
      emit(prefix + "Name", part.name);
      if (part.mode) emit(prefix + "Mode", *part.mode);
      emit(prefix + "Target", subpart_target(i));
      emit(prefix + "Shapes/Count", std::to_string(part.shapes.size()));
      for (std::size_t j = 0; j < part.shapes.size(); ++j)
        emit(prefix + "Shapes/" + std::to_string(j), part.shapes[j]);
    }
  }
  for (std::size_t i = 0; i < object.pin_attributes.size(); ++i)
    emit("Attribute/" + std::to_string(i), object.pin_attributes[i]);
}
}
