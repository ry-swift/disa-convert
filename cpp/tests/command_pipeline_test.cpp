#include "kicad_interop/command_pipeline.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

#ifndef KICAD_INTEROP_CPP_FIXTURE_ROOT
#define KICAD_INTEROP_CPP_FIXTURE_ROOT "."
#endif

namespace {

// pipeline 测试锁定 CLI 主分发抽薄后的关键行为：inspect 合同不漂移、领域 adapter 被正确调用、
// compare-source unsupported 不提前触发 IO、跨 kind export 继续阻断且不产生 artifact。
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

std::string read_fixture(const std::string& relative) {
  const auto path = std::filesystem::path(KICAD_INTEROP_CPP_FIXTURE_ROOT) / relative;
  std::ifstream input(path, std::ios::binary);
  require(static_cast<bool>(input), ("Unable to open fixture: " + path.string()).c_str());
  return std::string(std::istreambuf_iterator<char>(input), {});
}

bool has_diagnostic_code(const kicad_interop::CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code) return true;
  }
  return false;
}

void inspect_keeps_existing_symbol_contract() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "inspect",
      .input = "tlp250.kicad_sym",
      .source_bytes = source.size(),
  }, source);
  require(result.ok, "Expected pipeline inspect success.");
  require(result.format_id == "kicad-symbol-lib", "Expected existing formatId.");
  require(result.kind == "symbol-library", "Expected existing kind.");
  require(result.metrics.symbol_definition_count > 0U, "Expected symbol metrics.");
}

void converts_symbol_through_domain_adapter() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"symbol-ir-json"},
      .filename = "tlp250",
      .source_bytes = source.size(),
  }, source);
  require(result.ok, "Expected symbol pipeline convert success.");
  require(result.artifacts.size() == 1U, "Expected one symbol artifact.");
  require(result.artifacts.front().format_id == "symbol-ir-json", "Expected symbol IR artifact.");
}

void blocks_schematic_compare_source_without_artifact() {
  const auto source = read_fixture("MY-STM32/MY-STM32.kicad_sch");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "MY-STM32.kicad_sch",
      .formats = {"kicad-schematic"},
      .filename = "MY-STM32",
      .compare_source = source,
      .compare_source_name = "MY-STM32.kicad_sch",
      .source_bytes = source.size(),
  }, source);
  require(!result.ok, "Expected schematic compare-source to remain unsupported.");
  require(result.exit_code == 2, "Expected argument-class failure for unsupported compare-source.");
  require(result.artifacts.empty(), "Expected no schematic artifact after compare-source block.");
  require(has_diagnostic_code(result, "SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED"), "Expected explicit diagnostic.");
}

void routes_internal_footprint_adapter_and_blocks_cross_kind() {
  const auto dfoo = read_fixture("BUSPCI.json.dfoo");
  const auto footprint = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "BUSPCI.json.dfoo",
      .input_format = "disa-json-dfoo",
      .formats = {"kicad-footprint"},
      .filename = "BUSPCI",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require(footprint.ok, "Expected footprint adapter success.");
  require(footprint.artifacts.front().format_id == "kicad-footprint", "Expected KiCad footprint artifact.");

  const auto symbol = read_fixture("tlp250.kicad_sym");
  const auto blocked = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"kicad-footprint"},
      .filename = "tlp250",
      .source_bytes = symbol.size(),
  }, symbol);
  require(!blocked.ok, "Expected symbol to footprint route to be blocked.");
  require(blocked.artifacts.empty(), "Expected no cross-kind artifact.");
  require(has_diagnostic_code(blocked, "UNSUPPORTED_EXPORT"), "Expected unsupported export diagnostic.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(CommandPipeline, InspectKeepsExistingSymbolContract) { inspect_keeps_existing_symbol_contract(); }
TEST(CommandPipeline, ConvertsSymbolThroughDomainAdapter) { converts_symbol_through_domain_adapter(); }
TEST(CommandPipeline, BlocksSchematicCompareSourceWithoutArtifact) { blocks_schematic_compare_source_without_artifact(); }
TEST(CommandPipeline, RoutesInternalFootprintAdapterAndBlocksCrossKind) {
  routes_internal_footprint_adapter_and_blocks_cross_kind();
}
#else
int main() {
  try {
    inspect_keeps_existing_symbol_contract();
    converts_symbol_through_domain_adapter();
    blocks_schematic_compare_source_without_artifact();
    routes_internal_footprint_adapter_and_blocks_cross_kind();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
