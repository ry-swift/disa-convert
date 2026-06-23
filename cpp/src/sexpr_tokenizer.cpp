#include "kicad_interop/sexpr.hpp"

#include <cctype>
#include <sstream>
#include <string>
#include <vector>

namespace kicad_interop {
namespace {

// tokenizer 只识别 KiCad S-expression 的通用语法字符，并在最底层执行输入大小、token 数、嵌套深度
// 和 UTF-8 合法性限制。领域层拿到的应当已经是受控 token 流，不再重复承担资源防护。
std::string format_error_message(std::string_view message, const std::optional<SourcePosition>& position) {
  if (!position) {
    return std::string(message);
  }
  std::ostringstream out;
  out << message << " at " << position->line << ':' << position->column;
  return out.str();
}

bool is_space(char ch) {
  return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

bool is_delimiter(char ch) {
  return is_space(ch) || ch == '(' || ch == ')' || ch == ';';
}

bool is_number_atom(std::string_view value) {
  std::size_t index = 0;
  if (index < value.size() && (value[index] == '+' || value[index] == '-')) {
    ++index;
  }

  bool has_digit = false;
  while (index < value.size() && std::isdigit(static_cast<unsigned char>(value[index]))) {
    has_digit = true;
    ++index;
  }

  if (index < value.size() && value[index] == '.') {
    ++index;
    while (index < value.size() && std::isdigit(static_cast<unsigned char>(value[index]))) {
      has_digit = true;
      ++index;
    }
  }

  if (!has_digit) {
    return false;
  }

  if (index < value.size() && (value[index] == 'e' || value[index] == 'E')) {
    ++index;
    if (index < value.size() && (value[index] == '+' || value[index] == '-')) {
      ++index;
    }
    bool exponent_digit = false;
    while (index < value.size() && std::isdigit(static_cast<unsigned char>(value[index]))) {
      exponent_digit = true;
      ++index;
    }
    if (!exponent_digit) {
      return false;
    }
  }

  return index == value.size();
}

std::optional<unsigned char> hex_escape_byte(std::string_view source, std::size_t offset) {
  auto digit = [](char ch) -> std::optional<unsigned char> {
    if (ch >= '0' && ch <= '9') return static_cast<unsigned char>(ch - '0');
    if (ch >= 'a' && ch <= 'f') return static_cast<unsigned char>(10 + ch - 'a');
    if (ch >= 'A' && ch <= 'F') return static_cast<unsigned char>(10 + ch - 'A');
    return std::nullopt;
  };
  if (offset + 2U > source.size()) return std::nullopt;
  const auto high = digit(source[offset]);
  const auto low = digit(source[offset + 1U]);
  if (!high || !low) return std::nullopt;
  return static_cast<unsigned char>((*high << 4U) | *low);
}

std::size_t utf8_sequence_length(unsigned char byte) {
  if (byte < 0x80U) return 1U;
  if ((byte & 0xe0U) == 0xc0U) return 2U;
  if ((byte & 0xf0U) == 0xe0U) return 3U;
  if ((byte & 0xf8U) == 0xf0U) return 4U;
  return 0U;
}

char32_t decode_utf8(std::string_view source, std::size_t offset, std::size_t length) {
  const auto byte0 = static_cast<unsigned char>(source[offset]);
  if (length == 1U) return byte0;

  char32_t value = byte0 & ((1U << (7U - length)) - 1U);
  for (std::size_t i = 1; i < length; ++i) {
    const auto byte = static_cast<unsigned char>(source[offset + i]);
    value = (value << 6U) | (byte & 0x3fU);
  }
  return value;
}

class Scanner {
public:
  Scanner(std::string_view source, const SExprParseLimits& limits) : source_(source), limits_(limits) {
    if (source_.size() > limits_.max_input_bytes) {
      throw SExprParseError("S-expression input exceeds maxInputBytes");
    }
  }

  [[nodiscard]] bool done() const noexcept { return offset_ >= source_.size(); }
  [[nodiscard]] SourcePosition position() const noexcept { return {offset_, line_, column_}; }
  [[nodiscard]] char peek_ascii() const { return done() ? '\0' : source_[offset_]; }
  [[nodiscard]] std::string_view source() const noexcept { return source_; }
  [[nodiscard]] const SExprParseLimits& limits() const noexcept { return limits_; }

  void skip_ws_and_comments() {
    while (!done()) {
      const char ch = peek_ascii();
      if (is_space(ch)) {
        advance_codepoint();
      } else if (ch == ';') {
        while (!done() && peek_ascii() != '\n') {
          advance_codepoint();
        }
      } else {
        break;
      }
    }
  }

  void advance_codepoint() {
    // 只有 ASCII 括号、空白和分号参与 S-expression 语法识别；非 ASCII 文本仍必须通过 UTF-8 校验，
    // 并按一个源码列推进，便于错误位置和 KiCad 文本内容保持一致。
    const auto byte = static_cast<unsigned char>(source_[offset_]);
    const std::size_t length = utf8_sequence_length(byte);
    if (length == 0U || offset_ + length > source_.size()) {
      throw SExprParseError("invalid UTF-8 sequence", position());
    }
    for (std::size_t i = 1; i < length; ++i) {
      const auto continuation = static_cast<unsigned char>(source_[offset_ + i]);
      if ((continuation & 0xc0U) != 0x80U) {
        throw SExprParseError("invalid UTF-8 sequence", position());
      }
    }

    const char32_t value = decode_utf8(source_, offset_, length);
    if ((length == 2U && value < 0x80U) || (length == 3U && value < 0x800U) || (length == 4U && value < 0x10000U) ||
        (value >= 0xd800U && value <= 0xdfffU) || value > 0x10ffffU) {
      throw SExprParseError("invalid UTF-8 sequence", position());
    }

    offset_ += length;
    if (value == '\n') {
      ++line_;
      column_ = 1U;
    } else {
      ++column_;
    }
  }

private:
  std::string_view source_;
  const SExprParseLimits& limits_;
  std::size_t offset_ = 0;
  std::size_t line_ = 1;
  std::size_t column_ = 1;
};

SourceSpan single_char_span(const SourcePosition& start) {
  return {start, {start.offset + 1U, start.line, start.column + 1U}};
}

void check_token_count(std::size_t count, const SExprParseLimits& limits, const SourcePosition& position) {
  if (count > limits.max_tokens) {
    throw SExprParseError("S-expression input exceeds maxTokens", position);
  }
}

SExprToken scan_string(Scanner& scanner) {
  // 字符串 token 的 raw 保留含引号的原始文本，value 保存反转义后的内容；printer 可以据此安全
  // 重新转义，而不需要猜测源文件中使用了哪种转义写法。
  const SourcePosition start = scanner.position();
  std::string value;
  scanner.advance_codepoint();
  while (!scanner.done()) {
    const SourcePosition before = scanner.position();
    const char ch = scanner.peek_ascii();
    scanner.advance_codepoint();
    if (ch == '"') {
      const SourcePosition end = scanner.position();
      return {SExprTokenKind::Atom,
              SExprAtomType::String,
              value,
              std::string(scanner.source().substr(start.offset, end.offset - start.offset)),
              {start, end}};
    }
    if (ch == '\\') {
      if (scanner.done()) {
        throw SExprParseError("Unterminated escape sequence in string", scanner.position());
      }
      const char escaped = scanner.peek_ascii();
      scanner.advance_codepoint();
      switch (escaped) {
        case 'n':
          value.push_back('\n');
          break;
        case 'r':
          value.push_back('\r');
          break;
        case 't':
          value.push_back('\t');
          break;
        case 'x': {
          const auto offset = scanner.position().offset;
          if (const auto byte = hex_escape_byte(scanner.source(), offset)) {
            if (*byte > 0x7fU) {
              throw SExprParseError("hex escape byte is outside UTF-8 safe ASCII range", scanner.position());
            }
            scanner.advance_codepoint();
            scanner.advance_codepoint();
            value.push_back(static_cast<char>(*byte));
            break;
          }
          value.push_back(escaped);
          break;
        }
        default:
          value.push_back(escaped);
          break;
      }
    } else {
      value.append(scanner.source().substr(before.offset, scanner.position().offset - before.offset));
    }
  }
  throw SExprParseError("Unterminated string literal", start);
}

SExprToken scan_atom(Scanner& scanner) {
  // 非字符串 atom 的 raw 必须保留，尤其是数字；否则未编辑的 KiCad 数值可能被规范化成另一种浮点
  // 表示，破坏 source-preserving 回写。
  const SourcePosition start = scanner.position();
  while (!scanner.done() && !is_delimiter(scanner.peek_ascii())) {
    if (scanner.position().offset - start.offset >= scanner.limits().max_atom_bytes) {
      throw SExprParseError("S-expression atom exceeds maxAtomBytes", start);
    }
    scanner.advance_codepoint();
  }
  const SourcePosition end = scanner.position();
  const std::string raw(scanner.source().substr(start.offset, end.offset - start.offset));
  const SExprAtomType atom_type = is_number_atom(raw) ? SExprAtomType::Number : SExprAtomType::Symbol;
  return {SExprTokenKind::Atom, atom_type, raw, raw, {start, end}};
}

}  // namespace

SExprParseError::SExprParseError(std::string message)
    : std::runtime_error(format_error_message(message, std::nullopt)), message_(std::move(message)) {
}

SExprParseError::SExprParseError(std::string message, SourcePosition position)
    : std::runtime_error(format_error_message(message, position)), message_(std::move(message)), position_(position) {
}

std::vector<SExprToken> tokenize_s_expr(std::string_view source, const SExprParseLimits& limits) {
  Scanner scanner(source, limits);
  std::vector<SExprToken> tokens;
  std::vector<SourcePosition> open_lists;

  // open_lists 同时承担括号匹配和深度限制；未闭合错误定位到打开括号处，便于 PC 侧日志直接指向
  // 源文件中需要修复的位置。
  while (!scanner.done()) {
    scanner.skip_ws_and_comments();
    if (scanner.done()) break;

    const SourcePosition position = scanner.position();
    check_token_count(tokens.size() + 1U, limits, position);
    const char ch = scanner.peek_ascii();
    if (ch == '(') {
      open_lists.push_back(position);
      if (open_lists.size() > limits.max_depth) {
        throw SExprParseError("S-expression nesting exceeds maxDepth", position);
      }
      tokens.push_back({SExprTokenKind::Open, SExprAtomType::Symbol, {}, "(", single_char_span(position)});
      scanner.advance_codepoint();
    } else if (ch == ')') {
      if (open_lists.empty()) {
        throw SExprParseError("Unexpected closing parenthesis", position);
      }
      open_lists.pop_back();
      tokens.push_back({SExprTokenKind::Close, SExprAtomType::Symbol, {}, ")", single_char_span(position)});
      scanner.advance_codepoint();
    } else if (ch == '"') {
      tokens.push_back(scan_string(scanner));
    } else {
      tokens.push_back(scan_atom(scanner));
    }
  }

  if (!open_lists.empty()) {
    throw SExprParseError("Unclosed list", open_lists.back());
  }
  return tokens;
}

}  // namespace kicad_interop
