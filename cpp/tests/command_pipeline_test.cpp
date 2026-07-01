#include "test_support.hpp"

#include "kicad_interop/command_pipeline.hpp"

#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

// pipeline 测试锁定 CLI 主分发抽薄后的关键行为：inspect 合同不漂移、领域 adapter 被正确调用、
// compare-source unsupported 不提前触发 IO、跨 kind export 继续阻断且不产生 artifact。
using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

bool has_diagnostic_code(const kicad_interop::CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code) return true;
  }
  return false;
}

const char* kDsymWithDfooWords =
    "{\"Symbol\":[{\"ID\":\"s1\",\"Name\":\"X\",\"SubPart\":[{\"Name\":\"1\",\"Shapes\":[]}]}],"
    "\"SymbolAttribute\":[{\"ID\":\"a1\",\"Key\":\"K1\",\"Value\":\"Footprint\"},"
    "{\"ID\":\"a2\",\"Key\":\"K2\",\"Value\":\"PadStack\"}]}";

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

void accepts_explicit_xml_dfoo_and_blocks_dsym_mismatch() {
  const auto dfoo = read_fixture("BUSPCI.xml.dfoo");
  const auto accepted = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "BUSPCI.xml.dfoo",
      .input_format = "disa-xml-dfoo",
      .formats = {"footprint-ir-json"},
      .filename = "BUSPCI",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require(accepted.ok, "Expected explicit XML DFOO input format to succeed.");
  require(accepted.format_id == "disa-xml-dfoo", "Expected DFOO format id.");

  const auto blocked = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "BUSPCI.xml.dfoo",
      .input_format = "disa-xml-dsym",
      .formats = {"symbol-ir-json"},
      .filename = "BUSPCI",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require(!blocked.ok, "Expected explicit DSYM/DFOO mismatch to fail.");
  require(blocked.exit_code == 2, "Expected argument error exit code for format mismatch.");
  require(has_diagnostic_code(blocked, "CLI_ARGUMENT_ERROR"), "Expected argument error diagnostic.");
}

void converts_dfoo_batch_through_footprint_adapter() {
  const auto source = read_fixture("BUSPCI.json.dfoo");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "footprints",
      .input_format = "disa-json-dfoo",
      .formats = {"kicad-footprint"},
      .batch_files = {{"BUSPCI.json.dfoo", source}, {"BUSPCI-copy.json.dfoo", source}},
      .input_directory_name = "footprints",
      .source_bytes = source.size() * 2U,
  }, {});
  require(result.ok, "Expected DFOO batch footprint convert success.");
  require(result.kind == "footprint", "Expected footprint batch kind.");
  require(result.metrics.footprint_count == 2U, "Expected two batch footprints.");
  require(result.artifacts.size() == 2U, "Expected one KiCad footprint per DFOO file.");
  require(result.artifacts.front().filename == "BUSPCI.kicad_mod", "Expected first batch artifact filename.");
  require(result.artifacts.back().filename == "BUSPCI-copy.kicad_mod", "Expected second batch artifact filename.");
}

void accepts_explicit_json_dsym_with_dfoo_words() {
  const auto accepted = kicad_interop::run_command_pipeline({
      .command = "inspect",
      .input = "wordy.json.dsym",
      .input_format = "disa-json-dsym",
      .source_bytes = std::string(kDsymWithDfooWords).size(),
  }, kDsymWithDfooWords);
  require(accepted.ok, "Expected explicit JSON DSYM input format to succeed.");
  require(accepted.format_id == "disa-json-dsym", "Expected DSYM format id.");

  const auto blocked = kicad_interop::run_command_pipeline({
      .command = "inspect",
      .input = "wordy.json.dsym",
      .input_format = "disa-json-dfoo",
      .source_bytes = std::string(kDsymWithDfooWords).size(),
  }, kDsymWithDfooWords);
  require(!blocked.ok, "Expected explicit DFOO/DSYM mismatch to fail.");
  require(blocked.exit_code == 2, "Expected argument error exit code for format mismatch.");
  require(has_diagnostic_code(blocked, "CLI_ARGUMENT_ERROR"), "Expected argument error diagnostic.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(CommandPipeline, InspectKeepsExistingSymbolContract) { inspect_keeps_existing_symbol_contract(); }
TEST(CommandPipeline, ConvertsSymbolThroughDomainAdapter) { converts_symbol_through_domain_adapter(); }
TEST(CommandPipeline, BlocksSchematicCompareSourceWithoutArtifact) { blocks_schematic_compare_source_without_artifact(); }
TEST(CommandPipeline, RoutesInternalFootprintAdapterAndBlocksCrossKind) {
  routes_internal_footprint_adapter_and_blocks_cross_kind();
}
TEST(CommandPipeline, AcceptsExplicitXmlDfooAndBlocksDsymMismatch) {
  accepts_explicit_xml_dfoo_and_blocks_dsym_mismatch();
}
TEST(CommandPipeline, ConvertsDfooBatchThroughFootprintAdapter) {
  converts_dfoo_batch_through_footprint_adapter();
}
TEST(CommandPipeline, AcceptsExplicitJsonDsymWithDfooWords) {
  accepts_explicit_json_dsym_with_dfoo_words();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      inspect_keeps_existing_symbol_contract,
      converts_symbol_through_domain_adapter,
      blocks_schematic_compare_source_without_artifact,
      routes_internal_footprint_adapter_and_blocks_cross_kind,
      accepts_explicit_xml_dfoo_and_blocks_dsym_mismatch,
      converts_dfoo_batch_through_footprint_adapter,
      accepts_explicit_json_dsym_with_dfoo_words);
}
#endif
