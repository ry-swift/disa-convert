#include "kicad_interop/sexpr.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {
namespace {

SExprNode atom_from_token(const SExprToken& token) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = token.atom_type;
  node.value = token.value;
  node.raw = token.raw;
  node.span = token.span;
  return node;
}

SExprNode parse_node(const std::vector<SExprToken>& tokens, std::size_t& index, std::string_view source,
                     bool top_level) {
  if (index >= tokens.size()) {
    throw SExprParseError("Unexpected end of S-expression document");
  }

  const SExprToken& token = tokens[index];
  if (token.kind == SExprTokenKind::Atom) {
    ++index;
    return atom_from_token(token);
  }
  if (token.kind == SExprTokenKind::Close) {
    throw SExprParseError("Unexpected closing parenthesis", token.span.start);
  }

  SExprNode list;
  list.kind = SExprNodeKind::List;
  list.span.start = token.span.start;
  ++index;
  while (index < tokens.size() && tokens[index].kind != SExprTokenKind::Close) {
    list.items.push_back(parse_node(tokens, index, source, false));
  }
  if (index >= tokens.size()) {
    throw SExprParseError("Unclosed list", list.span.start);
  }
  list.span.end = tokens[index].span.end;
  ++index;
  if (top_level) {
    // 顶层节点带完整原文，后续 typed AST 可以在未编辑时按原格式保真回写。
    list.source_text = std::string(source);
  }
  return list;
}

std::optional<std::string> list_head(const SExprNode& node) {
  if (!node.is_list() || node.items.empty() || !node.items.front().is_atom()) {
    return std::nullopt;
  }
  return node.items.front().value;
}

}  // namespace

SExprDocument parse_s_expr_document(std::string_view source, const SExprParseLimits& limits) {
  const std::vector<SExprToken> tokens = tokenize_s_expr(source, limits);
  if (tokens.empty()) {
    throw SExprParseError("S-expression document is empty");
  }

  SExprDocument document;
  document.source = std::string(source);
  std::size_t index = 0;
  while (index < tokens.size()) {
    document.expressions.push_back(parse_node(tokens, index, source, true));
  }
  return document;
}

std::optional<DocumentRoot> detect_document_root(const SExprDocument& document) {
  // 文件扩展名不可靠：4xxx/74xGxx 这类无扩展名 fixture 必须靠根 token 识别。
  if (document.expressions.size() != 1U) {
    return std::nullopt;
  }

  const std::optional<std::string> head = list_head(document.expressions.front());
  if (!head) {
    return std::nullopt;
  }
  if (*head == "kicad_symbol_lib") {
    return DocumentRoot{*head, "kicad-symbol-lib", "symbol-library"};
  }
  if (*head == "gsch_symbol_lib") {
    return DocumentRoot{*head, "gsch-symbol-lib", "symbol-library"};
  }
  if (*head == "kicad_sch") {
    return DocumentRoot{*head, "kicad-schematic", "schematic"};
  }
  return std::nullopt;
}

}  // namespace kicad_interop
