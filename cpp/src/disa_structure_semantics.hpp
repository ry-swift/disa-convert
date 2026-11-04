#pragma once
#include "disa_semantic_properties.hpp"
#include <functional>

namespace disa_converter::detail {
void read_structure_semantics(const DisaXmlDocument& document, std::size_t node, SemanticObject& object);
void read_symbol_text_layout(const DisaXmlDocument& document, std::size_t node,
    const std::unordered_map<std::string, std::size_t>& ids, SemanticObject& object);
void emit_structure_semantics(const SemanticObject& object,
    const std::function<void(const std::string&, const std::string&)>& emit,
    const std::function<std::string(std::size_t)>& subpart_target);
void emit_attachment_semantics(const SemanticAttachmentMetadata& attachment,
    const std::function<void(const std::string&, const std::string&)>& emit,
    const std::function<std::string(double)>& number);
}
