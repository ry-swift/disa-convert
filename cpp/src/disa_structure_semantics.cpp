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
    SemanticSymbolStructure structure{disa_xml_bool(doc, node, "IsHomogeneous"), {}};
    for (const auto part : disa_xml_children(doc, node, "SubPart")) {
      structure.subparts.push_back({disa_xml_text(doc, part, "Name").value_or("1"),
          disa_xml_text(doc, part, "Mode"), values(doc, part, "Shapes")});
    }
    object.symbol_structure = std::move(structure);
    object.purpose = disa_xml_text(doc, node, "Purpose");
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

void read_symbol_text_layout(const DisaXmlDocument& doc, std::size_t node,
    const std::unordered_map<std::string, std::size_t>& ids, SemanticObject& object) {
  if (object.source_type != "SymbolText" && object.source_type != "SymbolAttribute") return;
  const auto found = ids.find(disa_xml_text(doc, node, "Text").value_or(""));
  if (found == ids.end()) return;
  const auto font = ids.find(disa_xml_text(doc, found->second, "FontDefinition").value_or(""));
  std::vector<std::pair<std::string, std::size_t>> definitions{{"Text2D/", found->second}};
  if (font != ids.end()) definitions.emplace_back("FontDefinition/", font->second);
  // 保留文字来源参数，不能将目标字体替代误作源字体已经无损表达。
  for (const auto& [prefix, definition] : definitions) {
    std::size_t expansion = 0;
    for (const auto child : doc.nodes[definition].children) {
      if (doc.nodes[child].type != DisaXmlNodeType::Element) continue;
      const auto& name = doc.nodes[child].name;
      auto key = prefix + name;
      if (name == "InvertedExpansion") key += "/" + std::to_string(expansion++);
      if (name == "OriginPoint") {
        for (const auto axis : {"X", "Y"})
          object.text_layout.emplace_back(key + "/" + axis, disa_xml_text(doc, child, axis).value_or("0"));
      } else {
        std::string value;
        for (const auto i : doc.nodes[child].children)
          if (doc.nodes[i].type == DisaXmlNodeType::Text || doc.nodes[i].type == DisaXmlNodeType::CData)
            value += doc.nodes[i].text;
        object.text_layout.emplace_back(std::move(key), std::move(value));
      }
    }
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

void emit_attachment_semantics(const SemanticAttachmentMetadata& attachment,
    const std::function<void(const std::string&, const std::string&)>& emit,
    const std::function<std::string(double)>& number) {
  emit("Source", attachment.source);
  emit("Board", attachment.board);
  emit("Mirror", attachment.mirror ? "true" : "false");
  emit("KeepRatio", attachment.keep_ratio ? "true" : "false");
  emit("Board/X", number(attachment.x));
  emit("Board/Y", number(attachment.y));
  emit("Board/Width", number(attachment.width));
  emit("Board/Height", number(attachment.height));
  emit("Board/Rotation", number(attachment.rotation));
  emit("Board/ChamferX", number(attachment.chamfer_x));
  emit("Board/ChamferY", number(attachment.chamfer_y));
  constexpr std::string_view corners[]{"ChamferUL", "ChamferUR", "ChamferLR", "ChamferLL"};
  for (std::size_t index = 0; index < attachment.corners.size(); ++index)
    emit("Board/" + std::string(corners[index]), attachment.corners[index]);
}
}
