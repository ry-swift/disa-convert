#pragma once

#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cctype>
#include <utility>

namespace disa_converter::detail {
inline SExprNode atom(std::string value, SExprAtomType type = SExprAtomType::Symbol) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = type;
  node.value = std::move(value);
  node.raw = type == SExprAtomType::String ? "" : node.value;
  return node;
}
inline SExprNode symbol_atom(std::string value) { return atom(std::move(value)); }
inline SExprNode string_atom(std::string value) { return atom(std::move(value), SExprAtomType::String); }
inline SExprNode number_atom(double value) { return atom(format_s_expr_decimal(value), SExprAtomType::Number); }
inline SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}
inline SExprNode source_stamp_atom(const std::string& value) {
  const bool safe = !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char ch) {
    return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == ':';
  });
  return safe ? symbol_atom(value) : string_atom(value);
}
SExprNode gftp_keepout_to_list(const FootprintKeepoutIR& keepout);
std::vector<SExprNode> gftp_region_to_nodes(const FootprintKeepoutIR& region);
}  // namespace disa_converter::detail
