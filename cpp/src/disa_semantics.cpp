#include "disa_semantics.hpp"

#include <stdexcept>

namespace disa_converter::detail {
std::string semantic_quote(std::string_view text) {
  SExprNode atom;
  atom.atom_type = SExprAtomType::String;
  atom.value = text;
  return print_s_expr_node(atom);
}

namespace {
void append_element(std::string& out, const DisaXmlDocument& doc, std::size_t index) {
  const auto& node = doc.nodes[index];
  out += "(element " + semantic_quote(node.name) + " (attributes";
  for (const auto& attr : node.attributes)
    out += " (" + semantic_quote(attr.name) + " " + semantic_quote(attr.value) + ")";
  out += ") (children";
  std::string text;
  const auto flush = [&] {
    if (!text.empty()) { out += " (text " + semantic_quote(text) + ")"; text.clear(); }
  };
  for (const auto child : node.children) {
    const auto& value = doc.nodes[child];
    if (value.type == DisaXmlNodeType::Text || value.type == DisaXmlNodeType::CData) text += value.text;
    else if (value.type == DisaXmlNodeType::Element) {
      flush(); out += ' '; append_element(out, doc, child);
    }
  }
  flush();
  out += "))";
  if (out.size() > kSemanticOutputLimit) throw std::length_error("完整语义输出超过 256 MiB 上限");
}
}  // namespace

std::string semantic_document_text(const SemanticDocument& doc, std::size_t scope,
                                  std::string_view source_name, std::string_view view,
                                  std::string_view focus) {
  std::string out = "(document (scope " + std::to_string(scope) + ") (source " + semantic_quote(source_name) +
      ") (kind " + (doc.footprint ? "dfoo" : "dsym") + ") (standard " +
      semantic_quote(doc.footprint ? "T/DISA 4001.23-2025" : "T/DISA 4001.22-2025") +
      ") (native_view " + std::string(view) + ") (focus";
  if (!focus.empty()) out += " " + semantic_quote(focus);
  else for (const auto& root : doc.roots) out += " " + semantic_quote(root.id);
  out += ") (model ";
  append_element(out, doc.xml, *doc.xml.root_index);
  out += "))";
  return out;
}

SExprParseLimits semantic_read_limits(std::size_t bytes) {
  if (bytes > kSemanticOutputLimit) throw std::length_error("完整语义输出超过 256 MiB 上限");
  // 输入 XML 深度最多 128；element/children 双层及协议外壳使用最多 288 层。
  // token 与 atom 预算由已经受限的生成文本决定，不改变外部 S-expression 默认限制。
  return {.max_input_bytes = bytes, .max_depth = 288, .max_tokens = bytes, .max_atom_bytes = bytes};
}

std::string attach_semantics(std::string native, const std::vector<std::string>& documents) {
  const auto end = native.find_last_of(')');
  if (end == native.npos) throw std::runtime_error("缺少目标文件根节点");
  native.resize(end);
  native += "\n(disa_semantics (version 1) (authority full) (units (length mm) (angle rad))"
            " (coordinates disa-2025)\n";
  for (const auto& document : documents) {
    if (native.size() > kSemanticOutputLimit || document.size() > kSemanticOutputLimit - native.size())
      throw std::length_error("完整语义输出超过 256 MiB 上限");
    native += document; native += '\n';
  }
  native += "))\n";
  (void)parse_s_expr_document(native, semantic_read_limits(native.size()));
  return native;
}
}  // namespace disa_converter::detail
