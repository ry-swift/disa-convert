#pragma once

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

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
enum class SExprPrintStyle { Compact, Expanded };

struct SExprParseLimits {
  std::size_t max_input_bytes = 5U * 1024U * 1024U;
  std::size_t max_depth = 128U;
  std::size_t max_tokens = 1000000U;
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

struct SExprPrintOptions {
  std::string indent = "\t";
  bool trailing_newline = true;
  std::size_t max_inline_atoms = 4U;
  SExprPrintStyle style = SExprPrintStyle::Compact;
};

std::vector<SExprToken> tokenize_s_expr(std::string_view source, const SExprParseLimits& limits = {});
SExprDocument parse_s_expr_document(std::string_view source, const SExprParseLimits& limits = {});
void validate_s_expr_document(std::string_view source, const SExprParseLimits& limits = {});
std::string print_s_expr_document(const SExprDocument& document, const SExprPrintOptions& options = {});
std::string print_s_expr_node(const SExprNode& node, const SExprPrintOptions& options = {});
inline constexpr int kSExprDecimalPlaces = 6;
inline constexpr double kSExprDecimalScale = 1000000.0;
double quantize_s_expr_decimal(double value);
std::string format_s_expr_decimal(double value);

}  // namespace disa_converter
