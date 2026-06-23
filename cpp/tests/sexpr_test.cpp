#include "../src/sexpr_ast_utils.hpp"

#include "test_support.hpp"

#include "kicad_interop/sexpr.hpp"

#include <stdexcept>
#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

const kicad_interop::SExprNode& root_of(const kicad_interop::SExprDocument& document) {
  require(document.expressions.size() == 1U, "Expected one root expression.");
  require(document.expressions.front().is_list(), "Expected root list.");
  return document.expressions.front();
}

std::string head_of(const kicad_interop::SExprNode& list) {
  require(list.is_list(), "Expected list.");
  require(!list.items.empty(), "Expected non-empty list.");
  require(list.items.front().is_atom(), "Expected atom list head.");
  return list.items.front().value;
}

bool has_child_head(const kicad_interop::SExprNode& list, const std::string& head) {
  for (const auto& item : list.items) {
    if (item.is_list() && !item.items.empty() && item.items.front().is_atom() && item.items.front().value == head) {
      return true;
    }
  }
  return false;
}

void verifies_internal_ast_helpers_preserve_parser_contract() {
  const auto document = kicad_interop::parse_s_expr_document(
      "(root (size 1.25 bad) (flag yes) hide (future yes) (known no) atom (empty))");
  const auto& root = root_of(document);
  const auto* size = kicad_interop::detail::first_child_list(root, "size");
  require(kicad_interop::detail::list_has_head(root, "root"), "Expected root helper to match list head.");
  require(kicad_interop::detail::list_head(root) == "root", "Expected list head value.");
  require(size != nullptr, "Expected first child list by head.");
  require(kicad_interop::detail::number_value(*size, 1).value_or(0.0) == 1.25, "Expected parsed number.");
  require(!kicad_interop::detail::number_value(*size, 2).has_value(), "Expected invalid number to be absent.");
  require(kicad_interop::detail::optional_boolean_child(root, "flag").value_or(false), "Expected yes/no child helper.");
  require(kicad_interop::detail::optional_boolean_or_flag_child(root, "hide").value_or(false),
          "Expected bare flag helper.");

  const auto unknowns = kicad_interop::detail::collect_unknown_entries(root, {"size", "flag", "known", "empty"});
  require(unknowns.size() == 1U, "Expected only unknown child lists to be retained.");
  require(unknowns.front().head == "future", "Expected unknown entry head.");
  require(kicad_interop::detail::list_head(unknowns.front().source) == "future", "Expected unknown entry source CST.");
}

void expect_parse_error(const std::string& source, kicad_interop::SExprParseLimits limits,
                        const std::string& message_part) {
  try {
    (void)kicad_interop::tokenize_s_expr(source, limits);
  } catch (const kicad_interop::SExprParseError& error) {
    require(std::string(error.what()).find(message_part) != std::string::npos, "Unexpected parse error message.");
    return;
  }
  throw std::runtime_error("Expected parse error.");
}

void tokenizes_spans_raw_atoms() {
  const std::string source = ";\n (kicad_symbol_lib (version -1.2700) (property \"A\\\\B\\\"C\" \"line\\n\"))";
  const auto tokens = kicad_interop::tokenize_s_expr(source);
  require(tokens.size() == 12U, "Expected token count.");
  require(tokens[0].kind == kicad_interop::SExprTokenKind::Open, "Expected open token.");
  require(tokens[0].span.start.line == 2U, "Expected line span.");
  require(tokens[0].span.start.column == 2U, "Expected column span.");
  require(tokens[1].value == "kicad_symbol_lib", "Expected root symbol.");
  require(tokens[4].atom_type == kicad_interop::SExprAtomType::Number, "Expected number atom.");
  require(tokens[4].raw == "-1.2700", "Expected raw number preservation.");
  require(tokens[8].atom_type == kicad_interop::SExprAtomType::String, "Expected string atom.");
  require(tokens[8].value == "A\\B\"C", "Expected unescaped string value.");
  require(tokens[9].value == "line\n", "Expected escaped newline value.");
}

void rejects_limits_and_bad_input() {
  kicad_interop::SExprParseLimits limits;
  limits.max_depth = 1U;
  expect_parse_error("((atom))", limits, "maxDepth");
  limits = {};
  limits.max_tokens = 2U;
  expect_parse_error("(a b)", limits, "maxTokens");
  limits = {};
  limits.max_atom_bytes = 3U;
  expect_parse_error("(abcd)", limits, "maxAtomBytes");
  limits = {};
  expect_parse_error("(\"bad", limits, "Unterminated string");
  expect_parse_error(std::string("(\xc3\x28)"), limits, "invalid UTF-8");
}

void parses_document_and_detects_roots() {
  verifies_internal_ast_helpers_preserve_parser_contract();
  const std::string source = "(kicad_symbol_lib (version 20251024) (unknown_node yes))";
  const auto document = kicad_interop::parse_s_expr_document(source);
  const auto& root = root_of(document);
  require(root.source_text == source, "Expected top-level source_text.");
  require(head_of(root) == "kicad_symbol_lib", "Expected root token.");
  require(has_child_head(root, "unknown_node"), "Expected unknown child list preservation.");
  const auto detected = kicad_interop::detect_document_root(document);
  require(detected.has_value(), "Expected detected document root.");
  require(detected->format_id == "kicad-symbol-lib", "Expected kicad-symbol-lib format id.");
}

void detects_fixture_roots() {
  struct FixtureExpectation {
    const char* path;
    const char* format_id;
    const char* kind;
  };
  const FixtureExpectation fixtures[] = {
      {"tlp250.kicad_sym", "kicad-symbol-lib", "symbol-library"},
      {"4xxx", "gsch-symbol-lib", "symbol-library"},
      {"74xGxx", "gsch-symbol-lib", "symbol-library"},
      {"MY-STM32/MY-STM32.kicad_sch", "kicad-schematic", "schematic"},
  };
  for (const auto& fixture : fixtures) {
    const auto document = kicad_interop::parse_s_expr_document(read_fixture(fixture.path));
    const auto detected = kicad_interop::detect_document_root(document);
    require(detected.has_value(), "Expected fixture root detection.");
    require(detected->format_id == fixture.format_id, "Unexpected fixture format id.");
    require(detected->kind == fixture.kind, "Unexpected fixture kind.");
  }
}

void printer_escapes_and_preserves_raw() {
  const auto document = kicad_interop::parse_s_expr_document("(root (n -1.2700) (s \"a\\\\b\\\"c\"))");
  const std::string printed = kicad_interop::print_s_expr_document(document, {.trailing_newline = false});
  require(printed.find("-1.2700") != std::string::npos, "Expected raw number preservation.");
  require(printed.find("\"a\\\\b\\\"c\"") != std::string::npos, "Expected string escaping.");
}

void printer_escapes_control_characters_reversibly() {
  const auto document = kicad_interop::parse_s_expr_document(std::string("(root \"A") + std::string(1, '\x01') + "\")");
  const std::string printed = kicad_interop::print_s_expr_document(document, {.trailing_newline = false});
  require(printed.find('\x01') == std::string::npos, "Expected no raw control character in printed output.");
  require(printed.find("\"A\\x01\"") != std::string::npos, "Expected hex control-character escape.");

  const auto reparsed = kicad_interop::parse_s_expr_document(printed);
  const auto& root = root_of(reparsed);
  require(root.items.size() == 2U, "Expected string atom after reparse.");
  require(root.items[1].value == std::string("A") + std::string(1, '\x01'),
          "Expected escaped control character to round-trip.");

  const auto del = kicad_interop::parse_s_expr_document("(root \"A\\x7F\")");
  const auto& del_root = root_of(del);
  require(del_root.items[1].value == std::string("A") + std::string(1, '\x7f'),
          "Expected DEL hex escape to parse.");
  const std::string del_printed = kicad_interop::print_s_expr_document(del, {.trailing_newline = false});
  require(del_printed.find("\\x7F") != std::string::npos, "Expected DEL to print as hex escape.");

  expect_parse_error("(root \"A\\x80\")", {}, "hex escape byte");
}

void round_trips_fixtures() {
  const char* fixtures[] = {"tlp250.kicad_sym", "4xxx", "74xGxx", "MY-STM32/MY-STM32.kicad_sch"};
  for (const char* fixture : fixtures) {
    const auto original = kicad_interop::parse_s_expr_document(read_fixture(fixture));
    const auto original_root = kicad_interop::detect_document_root(original);
    require(original_root.has_value(), "Expected original fixture root.");
    const std::string printed =
        kicad_interop::print_s_expr_document(original, {.style = kicad_interop::SExprPrintStyle::Kicad});
    const auto reparsed = kicad_interop::parse_s_expr_document(printed);
    const auto printed_root = kicad_interop::detect_document_root(reparsed);
    require(printed_root.has_value(), "Expected printed fixture root.");
    require(printed_root->format_id == original_root->format_id, "Expected root format round-trip.");

    const auto& root = root_of(reparsed);
    require(has_child_head(root, "generator") || has_child_head(root, "symbol"), "Expected representative child.");
    if (printed_root->format_id == "kicad-schematic") {
      require(has_child_head(root, "lib_symbols"), "Expected lib_symbols to survive schematic round-trip.");
    }
  }
}

void formats_decimals() {
  require(kicad_interop::format_s_expr_decimal(1.23456) == "1.2346", "Expected rounded decimal.");
  require(kicad_interop::format_s_expr_decimal(1.2) == "1.2", "Expected trimmed decimal.");
  require(kicad_interop::format_s_expr_decimal(0.0) == "0", "Expected zero decimal.");
  require(kicad_interop::format_s_expr_decimal(-0.00001) == "0", "Expected negative zero normalization.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(SExpr, TokenizesSpansRawAtoms) {
  tokenizes_spans_raw_atoms();
}
TEST(SExpr, RejectsLimitsAndBadInput) {
  rejects_limits_and_bad_input();
}
TEST(SExpr, ParsesDocumentAndDetectsRoots) {
  parses_document_and_detects_roots();
}
TEST(SExpr, DetectsFixtureRoots) {
  detects_fixture_roots();
}
TEST(SExpr, PrinterEscapesAndPreservesRaw) {
  printer_escapes_and_preserves_raw();
}
TEST(SExpr, PrinterEscapesControlCharactersReversibly) {
  printer_escapes_control_characters_reversibly();
}
TEST(SExpr, RoundTripsFixtures) {
  round_trips_fixtures();
}
TEST(SExpr, FormatsDecimals) {
  formats_decimals();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      tokenizes_spans_raw_atoms, rejects_limits_and_bad_input, parses_document_and_detects_roots, detects_fixture_roots,
      printer_escapes_and_preserves_raw, printer_escapes_control_characters_reversibly, round_trips_fixtures,
      formats_decimals);
}
#endif
