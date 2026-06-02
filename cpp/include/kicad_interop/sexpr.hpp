#pragma once

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

// S-expression 层是 KiCad/GSch 文本格式的最底层语法真相，只负责 token、span、raw 和原文保留。
// symbol/schematic typed AST 才解释领域语义；这样解析器遇到未来 KiCad 节点时仍能保存 CST，而不是
// 因“不认识”就丢内容。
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
  // KiCad/GSch 输入来自外部文件；进入领域 AST 前先限制总字节数、嵌套深度、token 数和单 atom 大小，
  // 避免恶意或异常文件在最底层耗尽内存与栈空间。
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
  // SExprNode 只表达通用 CST。symbol、pin、sheet 等 KiCad 语义由 typed AST 解释，避免底层节点结构
  // 被某个具体格式污染。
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

// DocumentRoot 是 CLI auto-detect 的唯一格式入口；不能退回到文件后缀判断，因为 PC 侧会传入 stdin
// 和无扩展名 GSch fixture，只有根 token 才是可靠依据。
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
// 解析结果保留原始 source、span 和 raw 文本，供未知节点、原始数字格式和未来 KiCad 字段在回写时
// 不被静默丢弃或重新规范化。
SExprDocument parse_s_expr_document(std::string_view source, const SExprParseLimits& limits = {});
std::optional<DocumentRoot> detect_document_root(const SExprDocument& document);
std::string print_s_expr_document(const SExprDocument& document, const SExprPrintOptions& options = {});
std::string print_s_expr_node(const SExprNode& node, const SExprPrintOptions& options = {});
std::string format_s_expr_decimal(double value);

}  // namespace kicad_interop
