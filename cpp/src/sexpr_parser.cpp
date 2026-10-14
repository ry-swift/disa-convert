#include "disa_converter/sexpr.hpp"
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {
namespace {

// parser 只负责通用 S-expression 语法，用于验证生成的 GSYM/GFTP。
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
    list.source_text = std::string(source);
  }
  return list;
}

}  // namespace

void validate_s_expr_document(std::string_view source, const SExprParseLimits& limits) {
  // tokenizer 已检查括号、编码及资源边界；转换自检无需再分配节点树和原文副本。
  if (tokenize_s_expr(source, limits).empty()) {
    throw SExprParseError("S-expression document is empty");
  }
}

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

}  // namespace disa_converter
