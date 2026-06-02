#include "kicad_interop/core_contract.hpp"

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

void imports_schematic_document_json() {
  const auto source = read_fixture("MY-STM32/MY-STM32.kicad_sch");
  const auto result = kicad_interop::run_schematic_command(
      {.command = "import", .input = "MY-STM32/MY-STM32.kicad_sch", .space = 2}, source);
  require(result.ok, "Expected schematic import success.");
  require(result.format_id == "kicad-schematic", "Expected schematic input format.");
  require(result.document_json.find("\"kind\":\"schematic\"") != std::string::npos, "Expected schematic document.");
  require(result.document_json.find("\"ir\"") != std::string::npos, "Expected schematic IR document.");
}

void converts_schematic_artifacts_with_metrics() {
  const auto source = read_fixture("MY-STM32/MY-STM32.kicad_sch");
  const auto result = kicad_interop::run_schematic_command(
      {.command = "convert",
       .input = "MY-STM32/MY-STM32.kicad_sch",
       .formats = {"schematic-ir-json", "kicad-schematic"},
       .filename = "MY-STM32"},
      source);
  require(result.ok, "Expected schematic convert success.");
  require(result.artifacts.size() == 2U, "Expected JSON and native artifacts.");
  require(result.artifacts[0].format_id == "schematic-ir-json", "Expected schematic-ir-json artifact.");
  require(result.artifacts[1].filename == "MY-STM32.kicad_sch", "Expected native schematic filename.");
  require(result.metrics.schematic_symbol_instance_count > 0U, "Expected schematic symbol metric.");
  require(result.metrics.connection_node_count > 0U, "Expected connection metric.");
}

void rejects_schematic_compare_source_argument() {
  const auto source = read_fixture("MY-STM32/MY-STM32.kicad_sch");
  const auto result = kicad_interop::run_schematic_command(
      {.command = "convert",
       .input = "MY-STM32/MY-STM32.kicad_sch",
       .formats = {"kicad-schematic"},
       .filename = "MY-STM32",
       .compare_source_requested = true,
       .compare_source_name = "missing.kicad_sch"},
      source);
  require(!result.ok, "Expected compare-source unsupported failure.");
  require(result.exit_code == 2, "Expected argument exit code.");
  require(result.artifacts.empty(), "Expected no artifacts.");
  require(result.diagnostics.size() == 1U, "Expected one diagnostic.");
  require(result.diagnostics.front().code == "SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED", "Expected compare diagnostic.");
  require(result.diagnostics.front().category == "arguments", "Expected argument category.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(SchematicCommand, ImportsSchematicDocumentJson) { imports_schematic_document_json(); }
TEST(SchematicCommand, ConvertsSchematicArtifactsWithMetrics) { converts_schematic_artifacts_with_metrics(); }
TEST(SchematicCommand, RejectsSchematicCompareSourceArgument) { rejects_schematic_compare_source_argument(); }
#else
int main() {
  try {
    imports_schematic_document_json();
    converts_schematic_artifacts_with_metrics();
    rejects_schematic_compare_source_argument();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
