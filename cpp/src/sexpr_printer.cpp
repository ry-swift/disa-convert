#include "disa_converter/sexpr.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace disa_converter {
namespace {

// printer 为 GSYM/GFTP 提供稳定的紧凑或展开输出。
std::string repeated(std::string_view value, std::size_t count) {
  std::string result;
  for (std::size_t i = 0; i < count; ++i) {
    result.append(value);
  }
  return result;
}

std::string escape_string(std::string_view value) {
  std::string out;
  for (const char ch : value) {
    const auto byte = static_cast<unsigned char>(ch);
    switch (ch) {
      case '\\':
        out += "\\\\";
        break;
      case '"':
        out += "\\\"";
        break;
      case '\n':
        out += "\\n";
        break;
      case '\r':
        out += "\\r";
        break;
      case '\t':
        out += "\\t";
        break;
      default:
        if (byte < 0x20U || byte == 0x7fU) {
          std::ostringstream escape;
          escape << "\\x" << std::uppercase << std::hex << std::setw(2) << std::setfill('0')
                 << static_cast<unsigned>(byte);
          out += escape.str();
        } else {
          out.push_back(ch);
        }
        break;
    }
  }
  return out;
}

std::string print_node(const SExprNode& node, const SExprPrintOptions& options, std::size_t depth);

std::string print_atom(const SExprNode& node) {
  if (node.atom_type == SExprAtomType::String) {
    return "\"" + escape_string(node.value) + "\"";
  }
  // 已解析 atom 优先复用 raw，新构造节点使用 canonical 值。
  return node.raw.empty() ? node.value : node.raw;
}

bool can_inline(const SExprNode& node, const SExprPrintOptions& options) {
  if (!node.is_list() || node.items.size() > options.max_inline_atoms) {
    return false;
  }
  for (const auto& item : node.items) {
    if (!item.is_atom()) {
      return false;
    }
  }
  return true;
}

std::string print_list(const SExprNode& node, const SExprPrintOptions& options, std::size_t depth) {
  if (node.items.empty()) {
    return "()";
  }

  if (options.style == SExprPrintStyle::Compact && can_inline(node, options)) {
    std::ostringstream out;
    out << '(';
    for (std::size_t i = 0; i < node.items.size(); ++i) {
      if (i != 0) out << ' ';
      out << print_node(node.items[i], options, depth);
    }
    out << ')';
    return out.str();
  }

  if (options.style == SExprPrintStyle::Expanded &&
      can_inline(node, {options.indent, options.trailing_newline, node.items.size(), options.style})) {
    std::ostringstream out;
    out << '(';
    for (std::size_t i = 0; i < node.items.size(); ++i) {
      if (i != 0) out << ' ';
      out << print_node(node.items[i], options, depth);
    }
    out << ')';
    return out.str();
  }

  const std::string current_indent = repeated(options.indent, depth);
  const std::string child_indent = repeated(options.indent, depth + 1U);
  std::ostringstream out;
  out << '(' << print_node(node.items.front(), options, depth + 1U);
  for (std::size_t i = 1; i < node.items.size(); ++i) {
    out << '\n' << child_indent << print_node(node.items[i], options, depth + 1U);
  }
  out << '\n' << current_indent << ')';
  return out.str();
}

std::string print_node(const SExprNode& node, const SExprPrintOptions& options, std::size_t depth) {
  return node.is_atom() ? print_atom(node) : print_list(node, options, depth);
}

}  // namespace

std::string print_s_expr_node(const SExprNode& node, const SExprPrintOptions& options) {
  return print_node(node, options, 0);
}

std::string print_s_expr_document(const SExprDocument& document, const SExprPrintOptions& options) {
  std::ostringstream out;
  for (std::size_t i = 0; i < document.expressions.size(); ++i) {
    if (i != 0) out << '\n';
    out << print_s_expr_node(document.expressions[i], options);
  }
  if (options.trailing_newline) {
    out << '\n';
  }
  return out.str();
}

double quantize_s_expr_decimal(double value) {
  if (!std::isfinite(value) || !std::isfinite(value * kSExprDecimalScale))
    throw std::invalid_argument("目标数值超出有限六位小数表达范围");
  const auto rounded = std::round(value * kSExprDecimalScale) / kSExprDecimalScale;
  return rounded == 0 ? 0.0 : rounded;
}

std::string format_s_expr_decimal(double value) {
  // 目标坐标与尺寸共用六位量化；源数字的 raw 文本仍原样输出。
  const double normalized = quantize_s_expr_decimal(value);

  std::ostringstream out;
  out << std::fixed << std::setprecision(kSExprDecimalPlaces) << normalized;
  std::string text = out.str();
  while (text.size() > 1U && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  return text == "-0" ? "0" : text;
}

}  // namespace disa_converter
