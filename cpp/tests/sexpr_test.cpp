#include "disa_converter/sexpr.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

void parses_prints_and_rejects_invalid_input() {
  const auto document = disa_converter::parse_s_expr_document("(root (text \"A\\nB\") (value 1.25))");
  require(document.expressions.size() == 1U, "Expected one expression.");
  const auto printed = disa_converter::print_s_expr_document(document);
  require(printed.find("\\n") != std::string::npos, "Expected escaped newline.");
  require(disa_converter::format_s_expr_decimal(-0.00001) == "0", "Expected normalized zero.");

  bool rejected = false;
  try {
    (void)disa_converter::parse_s_expr_document("(root");
  } catch (const disa_converter::SExprParseError&) {
    rejected = true;
  }
  require(rejected, "Expected unclosed list rejection.");
}

}  // namespace

int main() {
  try {
    parses_prints_and_rejects_invalid_input();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
