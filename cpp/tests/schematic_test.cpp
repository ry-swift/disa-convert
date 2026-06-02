#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/schematic.hpp"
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
  if (!condition) throw std::runtime_error(message);
}

std::string read_fixture(const std::string& relative) {
  const auto path = std::filesystem::path(KICAD_INTEROP_CPP_FIXTURE_ROOT) / relative;
  std::ifstream input(path, std::ios::binary);
  require(static_cast<bool>(input), ("Unable to open fixture: " + path.string()).c_str());
  return std::string(std::istreambuf_iterator<char>(input), {});
}

kicad_interop::KicadSchematicAst parse_schematic_text(const std::string& source) {
  return kicad_interop::parse_kicad_schematic(kicad_interop::parse_s_expr_document(source));
}

const char* synthetic_schematic() {
  return R"((kicad_sch
  (version 20250101)
  (generator "schematic_test")
  (uuid "root-uuid")
  (paper "A4")
  (lib_symbols
    (symbol "Device:R"
      (property "Reference" "R")
      (symbol "R_0_1"
        (pin passive line (at 0 0 0) (length 2.54) (name "~") (number "1"))))
    (future_lib yes))
  (symbol (lib_id "Device:R") (at 10 20 0) (unit 1) (body_style 1) (uuid "sym-1")
    (property "Reference" "R1" (at 10 20 0) (effects (font (size 1.27 1.27))))
    (pin "1" (uuid "pin-1"))
    (instances (project "test" (path "/" (reference "R1") (unit 1)))))
  (wire (pts (xy 0 0) (xy 10 0)) (stroke (width 0) (type default)) (uuid "wire-1"))
  (bus (pts (xy 0 1) (xy 10 1)) (stroke (width 0) (type default)) (uuid "bus-1"))
  (bus_entry (at 0 0 0) (size 2.54 2.54) (stroke (width 0) (type default)) (uuid "bus-entry-1"))
  (junction (at 1 1 0) (diameter 0) (color 0 0 0 0) (uuid "junction-1"))
  (no_connect (at 2 2 0) (uuid "nc-1"))
  (label "NET" (at 3 3 0) (effects (font (size 1.27 1.27))) (uuid "label-1"))
  (global_label "G" (shape input) (at 4 4 0) (uuid "glabel-1"))
  (hierarchical_label "H" (shape output) (at 5 5 0) (uuid "hlabel-1"))
  (sheet (at 6 6 0) (size 10 5) (uuid "sheet-1")
    (property "Sheetname" "S")
    (pin "IN" input (at 6 7 0) (uuid "sheet-pin-1"))
    (instances (path "/" (page "1"))))
  (sheet_instances (path "/" (page "1")))
  (future_schematic_token yes)
  (embedded_fonts no)))";
}

void parses_my_stm32_fixture() {
  const auto schematic = parse_schematic_text(read_fixture("MY-STM32/MY-STM32.kicad_sch"));
  const auto ir = kicad_interop::to_schematic_ir(schematic);
  require(schematic.format_id == "kicad-schematic", "Expected KiCad schematic format.");
  require(schematic.root_token == "kicad_sch", "Expected schematic root token.");
  require(!schematic.source_node.items.empty(), "Expected root source_node copy.");
  require(!schematic.lib_symbols.symbols.empty(), "Expected embedded lib_symbols.");
  require(!schematic.symbols.empty(), "Expected schematic symbols.");
  require(!schematic.wires.empty(), "Expected wires.");
  require(!schematic.junctions.empty(), "Expected junctions.");
  require(!schematic.sheet_instances.paths.empty(), "Expected sheet_instances root path.");
  require(schematic.sheet_instances.paths.front().path == "/", "Expected root sheet_instances path.");
  require(ir.lib_symbols.size() == schematic.lib_symbols.symbols.size(), "Expected embedded symbol IR parity.");
  require(ir.symbols.size() == schematic.symbols.size(), "Expected schematic symbol IR parity.");
}

void parses_synthetic_sch03_nodes_and_unknowns() {
  const auto schematic = parse_schematic_text(synthetic_schematic());
  const auto ir = kicad_interop::to_schematic_ir(schematic);
  require(schematic.lib_symbols.symbols.size() == 1U, "Expected synthetic lib symbol.");
  require(schematic.lib_symbols.unknown_entries.size() == 1U, "Expected lib_symbols unknown.");
  require(schematic.symbols.size() == 1U, "Expected one symbol instance.");
  require(schematic.buses.size() == 1U, "Expected one bus.");
  require(schematic.bus_entries.size() == 1U, "Expected one bus_entry.");
  require(schematic.no_connects.size() == 1U, "Expected one no_connect.");
  require(schematic.labels.size() == 1U, "Expected one label.");
  require(schematic.global_labels.size() == 1U, "Expected one global_label.");
  require(schematic.hierarchical_labels.size() == 1U, "Expected one hierarchical_label.");
  require(schematic.sheets.size() == 1U && schematic.sheets.front().pins.size() == 1U, "Expected sheet pin.");
  require(schematic.sheet_instances.paths.size() == 1U, "Expected sheet_instances.");
  require(schematic.unknown_entries.size() == 1U, "Expected future_schematic_token retention.");
  require(ir.symbols.front().id == "schematic-symbol:sym-1", "Expected UUID-based symbol ID.");
  require(ir.bus_entries.front().id == "bus-entry:bus-entry-1", "Expected bus entry ID.");
  require(ir.sheet_instances.paths.front().id == "sheet-instance/path:/", "Expected sheet_instances path ID.");
}

void rejects_wrong_root() {
  bool rejected = false;
  try {
    (void)parse_schematic_text("(kicad_symbol_lib (version 20250101))");
  } catch (const kicad_interop::SExprParseError&) {
    rejected = true;
  }
  require(rejected, "Expected wrong root rejection.");
}

void inspect_reports_schematic_metrics_without_baseline_warning() {
  const auto result = kicad_interop::inspect_source(read_fixture("MY-STM32/MY-STM32.kicad_sch"));
  require(result.ok, "Expected schematic inspect success.");
  require(result.format_id == "kicad-schematic", "Expected schematic format id.");
  require(result.metrics.schematic_symbol_instance_count > 0U, "Expected schematic symbol metric.");
  require(result.metrics.connection_node_count > 0U, "Expected connection metric.");
  for (const auto& diagnostic : result.diagnostics) {
    require(diagnostic.code != "CPP_PHASE26_BASELINE_ONLY", "Expected no schematic baseline warning.");
  }
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(Schematic, ParsesMyStm32Fixture) { parses_my_stm32_fixture(); }
TEST(Schematic, ParsesSyntheticSch03NodesAndUnknowns) { parses_synthetic_sch03_nodes_and_unknowns(); }
TEST(Schematic, RejectsWrongRoot) { rejects_wrong_root(); }
TEST(Schematic, InspectReportsSchematicMetricsWithoutBaselineWarning) {
  inspect_reports_schematic_metrics_without_baseline_warning();
}
#else
int main() {
  try {
    parses_my_stm32_fixture();
    parses_synthetic_sch03_nodes_and_unknowns();
    rejects_wrong_root();
    inspect_reports_schematic_metrics_without_baseline_warning();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
