#include "disa_converter/sexpr.hpp"

#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

void parses_prints_and_rejects_invalid_input() {
  const auto document = disa_converter::parse_s_expr_document("(root (text \"A\\nB\") (value 1.25))");
  require(document.expressions.size() == 1U, "Expected one expression.");
  const auto printed = disa_converter::print_s_expr_document(document);
  require(printed.find("\\n") != std::string::npos, "Expected escaped newline.");
  require(disa_converter::format_s_expr_decimal(-0.0000001) == "0", "六位量化须规范负零。");
  require(disa_converter::format_s_expr_decimal(-0.00001) == "-0.00001", "可表达的五位小数不能归零。");
  require(disa_converter::format_s_expr_decimal(1.2345674) == "1.234567", "坐标须保留六位小数。");
  require(disa_converter::format_s_expr_decimal(1.2345678) == "1.234568", "六位后的数值须统一舍入。");
  require(disa_converter::format_s_expr_decimal(1.23) == "1.23", "六位格式不得增加无效尾零。");

  bool rejected = false;
  try {
    (void)disa_converter::parse_s_expr_document("(root");
  } catch (const disa_converter::SExprParseError&) {
    rejected = true;
  }
  require(rejected, "Expected unclosed list rejection.");
}

std::optional<std::string> validation_error(std::string_view source,
                                          const disa_converter::SExprParseLimits& limits, bool build_tree) {
  try {
    if (build_tree) (void)disa_converter::parse_s_expr_document(source, limits);
    else disa_converter::validate_s_expr_document(source, limits);
    return std::nullopt;
  } catch (const disa_converter::SExprParseError& error) {
    return error.what();
  }
}

void validation_matches_parser() {
  const std::vector<std::string> sources{
      "", "  ; 注释\n", "atom", "()", "(a)(b)", "(root (v 1.25) \"中文\\n文本\")",
      "(root", ")", "(a))", "\"unfinished", "(a \"\\x7f\")", "(a \"\\xFF\")",
      std::string("(a ") + char(0xff) + ")", "(a \"\\\")"};
  const auto compare = [](std::string_view source, const disa_converter::SExprParseLimits& limits) {
    require(validation_error(source, limits, false) == validation_error(source, limits, true),
            "语法校验与完整解析的结果或错误位置不同");
  };
  for (const auto& source : sources) compare(source, {});
  disa_converter::SExprParseLimits limits{};
  limits.max_input_bytes = 3;
  compare("abcd", limits);
  limits = {}; limits.max_depth = 2;
  compare("(((a)))", limits);
  limits = {}; limits.max_tokens = 2;
  compare("(a)", limits);
  limits = {}; limits.max_atom_bytes = 3;
  compare("(long)", limits);
  require(validation_error("; only comment", {}, false).has_value(), "空文档必须拒绝");
  require(validation_error("(long)", limits, false).has_value(), "字段上限必须执行");
}

}  // namespace

int main() {
  try {
    parses_prints_and_rejects_invalid_input();
    validation_matches_parser();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
