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

kicad_interop::SymbolLibraryAst parse_library(const std::string& source) {
  return kicad_interop::parse_symbol_library(kicad_interop::parse_s_expr_document(source));
}

kicad_interop::SymbolLibraryIR parse_ir(const std::string& source) {
  return kicad_interop::to_symbol_library_ir(parse_library(source));
}

void reports_no_change_after_kicad_export_reparse() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto ast = parse_library(source);
  const auto before = kicad_interop::to_symbol_library_ir(ast);
  const auto artifact = kicad_interop::serialize_kicad_symbol_library(ast, before);
  const auto after = parse_ir(artifact);
  const auto changes = kicad_interop::diff_symbol_library_semantics(before, after);
  require(changes.empty(), "Expected no supported semantic change after KiCad export/reparse.");
}

void reports_property_pin_and_graphic_paths() {
  const auto before = parse_ir(read_fixture("tlp250.kicad_sym"));

  auto property_after = before;
  property_after.symbols.front().properties.front().value = "U_CHANGED";
  const auto property_changes = kicad_interop::diff_symbol_library_semantics(before, property_after);
  require(!property_changes.empty(), "Expected property semantic change.");
  require(property_changes.front().path == "$.symbols[0].properties[0].value", "Expected property value path.");

  auto pin_after = before;
  pin_after.symbols.front().units.back().pins.front().number = "99";
  const auto pin_changes = kicad_interop::diff_symbol_library_semantics(before, pin_after);
  require(!pin_changes.empty(), "Expected pin semantic change.");
  require(pin_changes.front().path.find(".pins[0].number") != std::string::npos, "Expected pin number path.");

  auto graphic_after = before;
  graphic_after.symbols.front().units.front().graphics.front().ast.start->x += 1.0;
  const auto graphic_changes = kicad_interop::diff_symbol_library_semantics(before, graphic_after);
  require(!graphic_changes.empty(), "Expected graphic semantic change.");
  require(graphic_changes.front().path.find(".graphics[0].geometry") != std::string::npos,
          "Expected graphic geometry path.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(SymbolDiff, ReportsNoChangeAfterKicadExportReparse) { reports_no_change_after_kicad_export_reparse(); }
TEST(SymbolDiff, ReportsPropertyPinAndGraphicPaths) { reports_property_pin_and_graphic_paths(); }
#else
int main() {
  try {
    reports_no_change_after_kicad_export_reparse();
    reports_property_pin_and_graphic_paths();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
