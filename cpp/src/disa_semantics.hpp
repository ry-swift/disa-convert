#pragma once

#include "disa_xml_document.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/sexpr.hpp"

namespace disa_converter::detail {
inline constexpr std::string_view kSemanticNamespace = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
inline constexpr std::size_t kSemanticOutputLimit = 256U * 1024U * 1024U;
struct SemanticRoot { std::string id, name; };
struct SemanticDocument {
  DisaXmlDocument xml;
  std::vector<SemanticRoot> roots;
  std::vector<Diagnostic> diagnostics;
  bool footprint = false;
};

SemanticDocument read_semantic_document(std::string_view source, bool footprint);
std::string semantic_document_text(const SemanticDocument& document, std::size_t scope,
                                  std::string_view source_name, std::string_view view,
                                  std::string_view focus = {});
std::string attach_semantics(std::string native, const std::vector<std::string>& documents);
SExprParseLimits semantic_read_limits(std::size_t bytes);
std::string semantic_quote(std::string_view text);
}  // namespace disa_converter::detail
