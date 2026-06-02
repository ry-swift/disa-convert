#pragma once

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

struct SourcePosition {
  std::size_t offset = 0;
  std::size_t line = 1;
  std::size_t column = 1;
};

struct SourceSpan {
  SourcePosition start;
  SourcePosition end;
};

enum class SExprTokenKind { Open, Close, Atom };
enum class SExprAtomType { Symbol, Number, String };
enum class SExprNodeKind { Atom, List };
enum class SExprPrintStyle { Compact, Kicad };

struct SExprParseLimits {
  // KiCad/GSch 输入来自外部文件；解析层必须先限制资源，再进入领域 AST。
  std::size_t max_input_bytes = 5U * 1024U * 1024U;
  std::size_t max_depth = 128U;
  std::size_t max_tokens = 200000U;
  std::size_t max_atom_bytes = 1024U * 1024U;
};

struct SExprToken {
  SExprTokenKind kind = SExprTokenKind::Atom;
  SExprAtomType atom_type = SExprAtomType::Symbol;
  std::string value;
  std::string raw;
  SourceSpan span;
};

class SExprParseError : public std::runtime_error {
 public:
  explicit SExprParseError(std::string message);
  SExprParseError(std::string message, SourcePosition position);

  [[nodiscard]] const std::string& message() const noexcept { return message_; }
  [[nodiscard]] const std::optional<SourcePosition>& position() const noexcept { return position_; }

 private:
  std::string message_;
  std::optional<SourcePosition> position_;
};

struct SExprNode {
  // Phase 27 只表达通用 CST；后续 KiCad typed AST 负责解释 symbol、pin 等领域语义。
  SExprNodeKind kind = SExprNodeKind::Atom;
  SExprAtomType atom_type = SExprAtomType::Symbol;
  std::string value;
  std::string raw;
  SourceSpan span;
  std::vector<SExprNode> items;
  std::string source_text;

  [[nodiscard]] bool is_atom() const noexcept { return kind == SExprNodeKind::Atom; }
  [[nodiscard]] bool is_list() const noexcept { return kind == SExprNodeKind::List; }
};

struct SExprDocument {
  std::vector<SExprNode> expressions;
  std::string source;
};

struct DocumentRoot {
  std::string root_token;
  std::string format_id;
  std::string kind;
};

struct SExprPrintOptions {
  std::string indent = "\t";
  bool trailing_newline = true;
  std::size_t max_inline_atoms = 4U;
  SExprPrintStyle style = SExprPrintStyle::Compact;
};

std::vector<SExprToken> tokenize_s_expr(std::string_view source, const SExprParseLimits& limits = {});
// 解析结果保留原始 source/span/raw，供未知节点和未来 KiCad 字段在回写时不被静默丢弃。
SExprDocument parse_s_expr_document(std::string_view source, const SExprParseLimits& limits = {});
std::optional<DocumentRoot> detect_document_root(const SExprDocument& document);
std::string print_s_expr_document(const SExprDocument& document, const SExprPrintOptions& options = {});
std::string print_s_expr_node(const SExprNode& node, const SExprPrintOptions& options = {});
std::string format_s_expr_decimal(double value);

}  // namespace kicad_interop
