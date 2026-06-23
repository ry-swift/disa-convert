#include "kicad_interop/sexpr.hpp"

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace kicad_interop {
namespace {

// printer 用于新构造或必须重排的 CST。若 AST 持有 source_text，调用方应优先复用原文；这里的 KiCad
// 风格只是稳定输出策略，不尝试复刻 KiCad GUI 的全部格式化细节。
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
  // 已解析的 symbol/number 优先复用 raw；只有新构造节点才走 canonical 输出，避免未改动的 KiCad
  // 数值格式被工具重写。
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

  if (options.style == SExprPrintStyle::Kicad &&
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

std::string format_s_expr_decimal(double value) {
  // 新构造的坐标和尺寸最多保留四位小数；解析自源文件的数字仍由 raw 保真输出，不经过这里规范化。
  const double rounded = std::round(value * 10000.0) / 10000.0;
  const double normalized = std::abs(rounded) < 0.00005 ? 0.0 : rounded;

  std::ostringstream out;
  out << std::fixed << std::setprecision(4) << normalized;
  std::string text = out.str();
  while (text.size() > 1U && text.back() == '0') {
    text.pop_back();
  }
  if (!text.empty() && text.back() == '.') {
    text.pop_back();
  }
  return text == "-0" ? "0" : text;
}

}  // namespace kicad_interop
