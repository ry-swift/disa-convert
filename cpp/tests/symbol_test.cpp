#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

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

kicad_interop::SymbolLibraryAst parse_library_text(const std::string& source) {
  return kicad_interop::parse_symbol_library(kicad_interop::parse_s_expr_document(source));
}

void parses_symbol_fixtures() {
  struct FixtureExpectation {
    const char* path;
    const char* format_id;
  };
  const FixtureExpectation fixtures[] = {
      {"tlp250.kicad_sym", "kicad-symbol-lib"},
      {"4xxx", "gsch-symbol-lib"},
      {"74xGxx", "gsch-symbol-lib"},
  };

  for (const auto& fixture : fixtures) {
    const auto document = kicad_interop::parse_s_expr_document(read_fixture(fixture.path));
    const auto root = kicad_interop::detect_document_root(document);
    require(root.has_value(), "Expected symbol fixture root.");
    require(root->format_id == fixture.format_id, "Expected root-token based format detection.");

    const auto library = kicad_interop::parse_symbol_library(document);
    const auto ir = kicad_interop::to_symbol_library_ir(library);
    require(!library.symbols.empty(), "Expected parsed symbols.");
    require(ir.symbols.size() == library.symbols.size(), "Expected IR symbol count parity.");
    require(!ir.symbols.front().id.empty(), "Expected stable symbol IR id.");
  }
}

void parses_supported_fields_from_tlp250() {
  const auto library = parse_library_text(read_fixture("tlp250.kicad_sym"));
  require(library.version.has_value(), "Expected library version.");
  require(library.generator == "kicad_symbol_editor", "Expected KiCad generator.");
  require(library.symbols.size() == 1U, "Expected TLP250 symbol.");

  const auto& symbol = library.symbols.front();
  require(symbol.name == "TLP250", "Expected symbol name.");
  require(symbol.pin_names.has_value() && symbol.pin_names->hidden == true, "Expected pin_names hide.");
  require(symbol.properties.size() >= 4U, "Expected properties.");
  require(!symbol.units.empty(), "Expected nested symbol units.");

  const auto ir = kicad_interop::to_symbol_library_ir(library);
  require(ir.symbols.front().properties.front().id == "symbol:TLP250/property:Reference",
          "Expected deterministic property id.");
  require(!ir.symbols.front().units.empty(), "Expected IR units.");
}

void preserves_unknown_entries_and_effective_hidden() {
  const std::string source =
      "(kicad_symbol_lib (version 20251024) (future_root yes)"
      " (symbol \"A/B\" (future_symbol yes)"
      "  (property \"Footprint\" \"\" (id 2) (effects hide))"
      "  (pin input line (at 0 0 0) (length 2.54) hide (name \"IN\") (number \"1\"))"
      "  (rectangle (start 0 0) (end 1 1) (future_graphic yes))))";
  const auto library = parse_library_text(source);
  require(library.unknown_entries.size() == 1U, "Expected root unknown entry preservation.");

  const auto& symbol = library.symbols.front();
  require(symbol.name == "A/B", "Expected slash-containing symbol name.");
  require(symbol.unknown_entries.size() == 1U, "Expected symbol unknown entry preservation.");
  require(symbol.properties.front().unknown_entries.size() == 1U, "Expected property id unknown preservation.");
  require(symbol.pins.front().hidden == true, "Expected flag-form pin hide.");
  require(symbol.graphics.front().unknown_entries.size() == 1U, "Expected graphic unknown entry preservation.");

  const auto ir = kicad_interop::to_symbol_library_ir(library);
  require(ir.symbols.front().id == "symbol:A%2FB", "Expected slash-escaped symbol id.");
  require(ir.symbols.front().properties.front().hidden == true, "Expected effects hide to become effective hidden.");
  require(ir.symbols.front().units.front().id == "symbol:A%2FB/unit:A%2FB", "Expected top-level virtual unit.");
  require(ir.symbols.front().units.front().pins.front().id == "symbol:A%2FB/unit:A%2FB/pin:1:IN",
          "Expected deterministic pin id.");
}

void inspect_reports_symbol_metrics_without_baseline_warning() {
  const auto result = kicad_interop::inspect_source("(gsch_symbol_lib (version 20211014) (symbol \"X\"))");
  require(result.ok, "Expected GSch symbol inspect success.");
  require(result.format_id == "gsch-symbol-lib", "Expected GSch format id.");
  require(result.metrics.symbol_definition_count == 1U, "Expected semantic symbol count.");
  // symbol-library 路线已经进入真实语义解析；inspect 不能再返回“只识别外壳”的 baseline warning，
  // 否则 PC 侧会低估当前 C++ CLI 的可用语义能力。
  require(result.diagnostics.empty(), "Expected no baseline warning for parsed symbol library.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(Symbol, ParsesSymbolFixtures) { parses_symbol_fixtures(); }
TEST(Symbol, ParsesSupportedFieldsFromTlp250) { parses_supported_fields_from_tlp250(); }
TEST(Symbol, PreservesUnknownEntriesAndEffectiveHidden) { preserves_unknown_entries_and_effective_hidden(); }
TEST(Symbol, InspectReportsSymbolMetricsWithoutBaselineWarning) {
  inspect_reports_symbol_metrics_without_baseline_warning();
}
#else
int main() {
  try {
    parses_symbol_fixtures();
    parses_supported_fields_from_tlp250();
    preserves_unknown_entries_and_effective_hidden();
    inspect_reports_symbol_metrics_without_baseline_warning();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
