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
  (generator "schematic_export_test")
  (uuid "root-uuid")
  (lib_symbols (symbol "Device:R" (property "Reference" "R") (symbol "R_0_1" (pin passive line (at 0 0 0) (length 1) (name "~") (number "1")))))
  (symbol (lib_id "Device:R") (at 1 2 0) (uuid "sym-1") (property "Reference" "R1") (pin "1" (uuid "pin-1")))
  (wire (pts (xy 0 0) (xy 1 0)) (uuid "wire-1"))
  (bus (pts (xy 0 1) (xy 1 1)) (uuid "bus-1"))
  (bus_entry (at 0 0 0) (size 1 1) (uuid "bus-entry-1"))
  (junction (at 1 1 0) (diameter 0) (uuid "junction-1"))
  (no_connect (at 2 2 0) (uuid "nc-1"))
  (label "NET" (at 3 3 0) (uuid "label-1"))
  (global_label "G" (shape input) (at 4 4 0) (uuid "glabel-1"))
  (hierarchical_label "H" (shape output) (at 5 5 0) (uuid "hlabel-1"))
  (sheet (at 6 6 0) (size 10 5) (uuid "sheet-1") (property "Sheetname" "S") (pin "IN" input (at 6 7 0) (uuid "sheet-pin-1")))
  (sheet_instances (path "/" (page "1")))))";
}

void serializes_schematic_ir_json_without_parser_internals() {
  const auto ast = parse_schematic_text(read_fixture("MY-STM32/MY-STM32.kicad_sch"));
  const auto json = kicad_interop::serialize_schematic_ir_json(kicad_interop::to_schematic_ir(ast), 2, true);
  for (const char* field : {"\"libSymbols\"", "\"symbols\"", "\"wires\"", "\"junctions\"", "\"sheetInstances\""}) {
    require(json.find(field) != std::string::npos, "Expected MY-STM32 schematic JSON field.");
  }
  for (const char* leak : {"source_text", "sourceText", "\"span\"", "unknownEntries", "\"raw\"", "SExprToken"}) {
    require(json.find(leak) == std::string::npos, "Schematic JSON must not leak parser internals.");
  }
}

void serializes_synthetic_sch03_collections() {
  const auto ast = parse_schematic_text(synthetic_schematic());
  const auto json = kicad_interop::serialize_schematic_ir_json(kicad_interop::to_schematic_ir(ast), 2, true);
  for (const char* field : {"\"buses\"", "\"busEntries\"", "\"noConnects\"", "\"labels\"",
                            "\"globalLabels\"", "\"hierarchicalLabels\"", "\"sheets\""}) {
    require(json.find(field) != std::string::npos, "Expected SCH-03 schematic JSON collection.");
  }
  require(json.find("\"electricalType\"") != std::string::npos, "Expected sheet pin electricalType.");
}

void exports_source_preserving_native_schematic() {
  const auto source = read_fixture("MY-STM32/MY-STM32.kicad_sch");
  const auto ast = parse_schematic_text(source);
  const auto exported = kicad_interop::export_schematic_artifacts(
      ast, kicad_interop::to_schematic_ir(ast), {.formats = {"kicad-schematic"}, .filename = "MY-STM32"});
  require(exported.ok, "Expected native schematic export success.");
  require(exported.artifacts.size() == 1U, "Expected one native artifact.");
  require(exported.artifacts.front().filename == "MY-STM32.kicad_sch", "Expected deterministic native filename.");
  require(exported.artifacts.front().content == source, "Expected source-preserving schematic content.");
  (void)kicad_interop::parse_kicad_schematic(kicad_interop::parse_s_expr_document(exported.artifacts.front().content));
}

void exports_schematic_json_artifact_and_blocks_unsupported() {
  const auto ast = parse_schematic_text(synthetic_schematic());
  const auto ir = kicad_interop::to_schematic_ir(ast);
  const auto json = kicad_interop::export_schematic_artifacts(
      ast, ir, {.formats = {"schematic-ir-json"}, .filename = "MY-STM32"});
  require(json.ok, "Expected schematic JSON export success.");
  require(json.artifacts.front().filename == "MY-STM32.json", "Expected deterministic JSON filename.");
  require(json.artifacts.front().format_id == "schematic-ir-json", "Expected schematic-ir-json artifact.");

  const auto blocked = kicad_interop::export_schematic_artifacts(
      ast, ir, {.formats = {"symbol-ir-json"}, .filename = "bad"});
  require(!blocked.ok, "Expected unsupported schematic export failure.");
  require(blocked.artifacts.empty(), "Expected no unsupported artifact.");
  require(blocked.diagnostics.front().code == "UNSUPPORTED_SCHEMATIC_EXPORT", "Expected unsupported diagnostic.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(SchematicExport, SerializesSchematicIrJsonWithoutParserInternals) {
  serializes_schematic_ir_json_without_parser_internals();
}
TEST(SchematicExport, SerializesSyntheticSch03Collections) { serializes_synthetic_sch03_collections(); }
TEST(SchematicExport, ExportsSourcePreservingNativeSchematic) { exports_source_preserving_native_schematic(); }
TEST(SchematicExport, ExportsSchematicJsonArtifactAndBlocksUnsupported) {
  exports_schematic_json_artifact_and_blocks_unsupported();
}
#else
int main() {
  try {
    serializes_schematic_ir_json_without_parser_internals();
    serializes_synthetic_sch03_collections();
    exports_source_preserving_native_schematic();
    exports_schematic_json_artifact_and_blocks_unsupported();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
