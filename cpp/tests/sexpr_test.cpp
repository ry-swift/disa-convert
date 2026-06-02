#include "kicad_interop/sexpr.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

#ifndef KICAD_INTEROP_CPP_FIXTURE_ROOT
#define KICAD_INTEROP_CPP_FIXTURE_ROOT "."
#endif

namespace {

void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

std::string read_fixture(const std::string& relative) {
  const auto path = std::filesystem::path(KICAD_INTEROP_CPP_FIXTURE_ROOT) / relative;
  std::ifstream input(path, std::ios::binary);
  require(static_cast<bool>(input), ("Unable to open fixture: " + path.string()).c_str());
  return std::string(std::istreambuf_iterator<char>(input), {});
}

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

void round_trips_fixtures() {
  const char* fixtures[] = {"tlp250.kicad_sym", "4xxx", "74xGxx", "MY-STM32/MY-STM32.kicad_sch"};
  for (const char* fixture : fixtures) {
    const auto original = kicad_interop::parse_s_expr_document(read_fixture(fixture));
    const auto original_root = kicad_interop::detect_document_root(original);
    require(original_root.has_value(), "Expected original fixture root.");
    const std::string printed = kicad_interop::print_s_expr_document(
        original, {.style = kicad_interop::SExprPrintStyle::Kicad});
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
TEST(SExpr, TokenizesSpansRawAtoms) { tokenizes_spans_raw_atoms(); }
TEST(SExpr, RejectsLimitsAndBadInput) { rejects_limits_and_bad_input(); }
TEST(SExpr, ParsesDocumentAndDetectsRoots) { parses_document_and_detects_roots(); }
TEST(SExpr, DetectsFixtureRoots) { detects_fixture_roots(); }
TEST(SExpr, PrinterEscapesAndPreservesRaw) { printer_escapes_and_preserves_raw(); }
TEST(SExpr, RoundTripsFixtures) { round_trips_fixtures(); }
TEST(SExpr, FormatsDecimals) { formats_decimals(); }
#else
int main() {
  try {
    tokenizes_spans_raw_atoms();
    rejects_limits_and_bad_input();
    parses_document_and_detects_roots();
    detects_fixture_roots();
    printer_escapes_and_preserves_raw();
    round_trips_fixtures();
    formats_decimals();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
