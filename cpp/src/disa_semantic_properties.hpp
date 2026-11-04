#pragma once

#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_xml_document.hpp"

#include "disa_converter/array_view.hpp"
#include <unordered_map>

namespace disa_converter::detail {
struct SemanticBinding {
  std::string source_type;
  std::string source_id;
  std::string target_path;
};
std::unordered_map<std::string, SemanticProperties> collect_semantic_properties(
    const DisaXmlDocument& document, bool footprint);
void consume_native_output_budget(const SExprNode& root, std::size_t& budget);
void append_semantic_properties(SExprNode& target, const SemanticProperties& properties,
                               ArrayView<SemanticBinding> bindings,
                               std::size_t output_budget = 256U * 1024U * 1024U);
}  // namespace disa_converter::detail
