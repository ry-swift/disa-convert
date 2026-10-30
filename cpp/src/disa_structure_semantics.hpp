#pragma once
#include "disa_semantic_properties.hpp"
#include <functional>

namespace disa_converter::detail {
void read_structure_semantics(const DisaXmlDocument& document, std::size_t node, SemanticObject& object);
void emit_structure_semantics(const SemanticObject& object,
    const std::function<void(const std::string&, const std::string&)>& emit,
    const std::function<std::string(std::size_t)>& subpart_target);
}
