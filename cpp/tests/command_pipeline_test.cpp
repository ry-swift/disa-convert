#include "test_support.hpp"

#include "kicad_interop/command_pipeline.hpp"

#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

// pipeline 测试锁定 CLI 主分发抽薄后的关键行为：inspect 合同不漂移、领域 adapter 被正确调用、
// compare-source unsupported 不提前触发 IO、footprint adapter 走显式 kind，跨 kind export 继续阻断且不产生 artifact。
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

void converts_auto_symbol_output_to_detected_format() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"auto", "symbol-ir-json"},
      .filename = "tlp250",
      .source_bytes = source.size(),
  }, source);
  require(result.ok, "Expected symbol auto output convert success.");
  require(result.format_id == "kicad-symbol-lib", "Expected top-level formatId to remain input format.");
  require(result.artifacts.size() == 2U, "Expected auto output plus explicit IR artifact.");
  require(result.artifacts[0].format_id == "kicad-symbol-lib", "Expected auto token to resolve first.");
  require(result.artifacts[0].filename == "tlp250.kicad_sym", "Expected KiCad symbol filename.");
  require(result.artifacts[1].format_id == "symbol-ir-json", "Expected explicit output order to be preserved.");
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

void routes_footprint_adapter_and_blocks_cross_kind() {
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

void converts_dsym_auto_output_to_gsch_symbol_library() {
  const auto json = read_fixture("video_schlib_VCC.json.dsym");
  const auto json_result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "video_schlib_VCC.json.dsym",
      .formats = {"auto"},
      .filename = "video_schlib_VCC",
      .source_bytes = json.size(),
  }, json);
  require(json_result.ok, "Expected JSON DSYM auto output success.");
  require(json_result.format_id == "disa-json-dsym", "Expected JSON DSYM top-level format.");
  require(json_result.artifacts.size() == 1U, "Expected one JSON DSYM artifact.");
  require(json_result.artifacts.front().format_id == "gsch-symbol-lib", "Expected JSON DSYM GSYM artifact format.");
  require(json_result.artifacts.front().filename == "video_schlib_VCC.gsym", "Expected JSON DSYM GSYM filename.");
  require(json_result.artifacts.front().content.find("(gsch_symbol_lib") == 0U,
          "Expected JSON DSYM GSYM root node.");

  const auto xml = read_fixture("video_schlib_VCC.xml.dsym");
  const auto xml_result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "video_schlib_VCC.xml.dsym",
      .formats = {"auto"},
      .filename = "video_schlib_VCC",
      .source_bytes = xml.size(),
  }, xml);
  require(xml_result.ok, "Expected XML DSYM auto output success.");
  require(xml_result.format_id == "disa-xml-dsym", "Expected XML DSYM top-level format.");
  require(xml_result.artifacts.size() == 1U, "Expected one XML DSYM artifact.");
  require(xml_result.artifacts.front().format_id == "gsch-symbol-lib", "Expected XML DSYM GSYM artifact format.");
  require(xml_result.artifacts.front().filename == "video_schlib_VCC.gsym", "Expected XML DSYM GSYM filename.");
  require(xml_result.artifacts.front().content.find("(gsch_symbol_lib") == 0U,
          "Expected XML DSYM GSYM root node.");
}

void converts_dfoo_auto_output_to_gftp() {
  const auto json = read_fixture("BUSPCI.json.dfoo");
  const auto json_result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "BUSPCI.json.dfoo",
      .formats = {"auto"},
      .filename = "BUSPCI",
      .source_bytes = json.size(),
  }, json);
  require(json_result.ok, "Expected JSON DFOO auto output success.");
  require(json_result.format_id == "disa-json-dfoo", "Expected JSON DFOO top-level format.");
  require(json_result.artifacts.size() == 1U, "Expected one GFTP artifact.");
  require(json_result.artifacts.front().format_id == "gftp-footprint", "Expected JSON DFOO auto output to GFTP.");
  require(json_result.artifacts.front().filename == "BUSPCI.gftp", "Expected JSON DFOO GFTP filename.");

  const auto xml = read_fixture("BUSPCI.xml.dfoo");
  const auto xml_result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "BUSPCI.xml.dfoo",
      .formats = {"auto"},
      .filename = "BUSPCI",
      .source_bytes = xml.size(),
  }, xml);
  require(xml_result.ok, "Expected XML DFOO auto output success.");
  require(xml_result.format_id == "disa-xml-dfoo", "Expected XML DFOO top-level format.");
  require(xml_result.artifacts.size() == 1U, "Expected one XML DFOO GFTP artifact.");
  require(xml_result.artifacts.front().format_id == "gftp-footprint", "Expected XML DFOO auto output to GFTP.");
  require(xml_result.artifacts.front().filename == "BUSPCI.gftp", "Expected XML DFOO GFTP filename.");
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

void converts_dfoo_batch_auto_output_to_gftp_artifacts() {
  const auto source = read_fixture("BUSPCI.json.dfoo");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "footprints",
      .input_format = "disa-json-dfoo",
      .formats = {"auto"},
      .batch_files = {{"BUSPCI.json.dfoo", source}, {"BUSPCI-copy.json.dfoo", source}},
      .input_directory_name = "footprints",
      .source_bytes = source.size() * 2U,
  }, {});
  require(result.ok, "Expected DFOO batch auto output success.");
  require(result.kind == "footprint", "Expected footprint batch kind.");
  require(result.format_id == "disa-json-dfoo", "Expected DFOO batch input format id.");
  require(result.artifacts.size() == 2U, "Expected one GFTP artifact per DFOO file.");
  require(result.artifacts.front().format_id == "gftp-footprint", "Expected first batch artifact to be GFTP.");
  require(result.artifacts.back().format_id == "gftp-footprint", "Expected second batch artifact to be GFTP.");
  require(result.artifacts.front().filename == "BUSPCI.gftp", "Expected first GFTP batch filename.");
  require(result.artifacts.back().filename == "BUSPCI-copy.gftp", "Expected second GFTP batch filename.");
}

void converts_dsym_batch_auto_output_to_gsch_artifacts() {
  const auto source = read_fixture("video_schlib_VCC.xml.dsym");
  const auto result = kicad_interop::run_command_pipeline({
      .command = "convert",
      .input = "symbols",
      .input_format = "disa-xml-dsym",
      .formats = {"auto"},
      .batch_files = {{"video_schlib_VCC.xml.dsym", source}},
      .input_directory_name = "symbols",
      .source_bytes = source.size(),
  }, {});
  require(result.ok, "Expected DSYM batch auto output success.");
  require(result.artifacts.size() == 1U, "Expected one batch GSYM artifact.");
  require(result.artifacts.front().format_id == "gsch-symbol-lib", "Expected batch GSYM artifact format.");
  require(result.artifacts.front().filename == "symbols.gsym", "Expected directory basename GSYM filename.");
  require(result.artifacts.front().content.find("(gsch_symbol_lib") == 0U,
          "Expected batch GSYM root node.");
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
TEST(CommandPipeline, ConvertsAutoSymbolOutputToDetectedFormat) { converts_auto_symbol_output_to_detected_format(); }
TEST(CommandPipeline, BlocksSchematicCompareSourceWithoutArtifact) { blocks_schematic_compare_source_without_artifact(); }
TEST(CommandPipeline, RoutesFootprintAdapterAndBlocksCrossKind) {
  routes_footprint_adapter_and_blocks_cross_kind();
}
TEST(CommandPipeline, AcceptsExplicitXmlDfooAndBlocksDsymMismatch) {
  accepts_explicit_xml_dfoo_and_blocks_dsym_mismatch();
}
TEST(CommandPipeline, ConvertsDsymAutoOutputToGschSymbolLibrary) {
  converts_dsym_auto_output_to_gsch_symbol_library();
}
TEST(CommandPipeline, ConvertsDfooAutoOutputToGftp) { converts_dfoo_auto_output_to_gftp(); }
TEST(CommandPipeline, ConvertsDfooBatchThroughFootprintAdapter) {
  converts_dfoo_batch_through_footprint_adapter();
}
TEST(CommandPipeline, ConvertsDfooBatchAutoOutputToGftpArtifacts) {
  converts_dfoo_batch_auto_output_to_gftp_artifacts();
}
TEST(CommandPipeline, ConvertsDsymBatchAutoOutputToGschArtifacts) {
  converts_dsym_batch_auto_output_to_gsch_artifacts();
}
TEST(CommandPipeline, AcceptsExplicitJsonDsymWithDfooWords) {
  accepts_explicit_json_dsym_with_dfoo_words();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      inspect_keeps_existing_symbol_contract,
      converts_symbol_through_domain_adapter,
      converts_auto_symbol_output_to_detected_format,
      blocks_schematic_compare_source_without_artifact,
      routes_footprint_adapter_and_blocks_cross_kind,
      accepts_explicit_xml_dfoo_and_blocks_dsym_mismatch,
      converts_dsym_auto_output_to_gsch_symbol_library,
      converts_dfoo_auto_output_to_gftp,
      converts_dfoo_batch_through_footprint_adapter,
      converts_dfoo_batch_auto_output_to_gftp_artifacts,
      converts_dsym_batch_auto_output_to_gsch_artifacts,
      accepts_explicit_json_dsym_with_dfoo_words);
}
#endif
