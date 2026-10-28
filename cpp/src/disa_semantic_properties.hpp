#pragma once

#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_xml_document.hpp"

#include <span>
#include <unordered_map>

namespace disa_converter::detail {
struct SemanticBinding {
  std::string source_type;
  std::string source_id;
  std::string target_path;
};
std::unordered_map<std::string, SemanticProperties> collect_semantic_properties(
    const DisaXmlDocument& document, bool footprint);
void append_semantic_properties(SExprNode& target, const SemanticProperties& properties,
                               std::span<const SemanticBinding> bindings, bool symbol = false,
                               std::size_t* remaining_output_bytes = nullptr);
}  // namespace disa_converter::detail
