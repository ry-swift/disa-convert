#include "disa_symbol_test_support.hpp"

#include <algorithm>
#include <string>
#include <vector>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::artifact_with_format;
using kicad_interop::test::has_result_diagnostic_code;
using kicad_interop::test::parse_library;
using kicad_interop::test::read_fixture;
using kicad_interop::test::require;
using kicad_interop::test::require_symbol_semantics_equal_ignoring_document_metadata;

void round_trips_kicad_through_disa_json_and_xml_losslessly() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const kicad_interop::SymbolCommandRequest export_request{
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"disa-json-dsym", "disa-xml-dsym"},
      .filename = "tlp250",
      .space = 2,
  };
  const auto exported = kicad_interop::run_symbol_command(export_request, source);
  require(exported.ok, "Expected KiCad to DISA export success.");
  const auto& json = artifact_with_format(exported, "disa-json-dsym").content;
  const auto& xml = artifact_with_format(exported, "disa-xml-dsym").content;
  require(json.find("KicadInteropLossless") != std::string::npos, "Expected JSON lossless extension.");
  require(xml.find("KicadInteropLossless") != std::string::npos, "Expected XML lossless extension.");

  const kicad_interop::SymbolCommandRequest json_back_request{
      .command = "convert",
      .input = "tlp250.json.dsym",
      .input_format = "disa-json-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  };
  const auto json_back = kicad_interop::run_symbol_command(json_back_request, json);
  require(json_back.ok, "Expected DISA JSON to KiCad compare-source success.");

  const kicad_interop::SymbolCommandRequest xml_back_request{
      .command = "convert",
      .input = "tlp250.xml.dsym",
      .input_format = "disa-xml-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  };
  const auto xml_back = kicad_interop::run_symbol_command(xml_back_request, xml);
  require(xml_back.ok, "Expected DISA XML to KiCad compare-source success.");
}

void cross_round_trips_disa_json_and_xml_with_lossless_source() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto exported = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.kicad_sym",
          .formats = {"disa-json-dsym", "disa-xml-dsym"},
          .filename = "tlp250",
          .space = 2,
      },
      source);
  require(exported.ok, "Expected initial DISA export success.");
  const auto& json = artifact_with_format(exported, "disa-json-dsym").content;
  const auto& xml = artifact_with_format(exported, "disa-xml-dsym").content;

  const auto xml_from_json = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"disa-xml-dsym"},
          .filename = "tlp250-from-json",
          .space = 2,
      },
      json);
  require(xml_from_json.ok, "Expected DISA JSON to XML success.");
  const auto xml_to_kicad = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250-from-json.xml.dsym",
          .input_format = "disa-xml-dsym",
          .formats = {"kicad-symbol-lib"},
          .compare_source = source,
          .compare_source_name = "tlp250.kicad_sym",
          .space = 2,
      },
      artifact_with_format(xml_from_json, "disa-xml-dsym").content);
  require(xml_to_kicad.ok, "Expected DISA JSON to XML to KiCad compare-source success.");

  const auto json_from_xml = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.xml.dsym",
          .input_format = "disa-xml-dsym",
          .formats = {"disa-json-dsym"},
          .filename = "tlp250-from-xml",
          .space = 2,
      },
      xml);
  require(json_from_xml.ok, "Expected DISA XML to JSON success.");
  const auto json_to_kicad = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250-from-xml.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"kicad-symbol-lib"},
          .compare_source = source,
          .compare_source_name = "tlp250.kicad_sym",
          .space = 2,
      },
      artifact_with_format(json_from_xml, "disa-json-dsym").content);
  require(json_to_kicad.ok, "Expected DISA XML to JSON to KiCad compare-source success.");
}

void round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly() {
  const auto source = read_fixture("74xGxx");
  const auto source_ir = to_symbol_library_ir(parse_library(source));
  require(source_ir.symbols.size() > 1U, "Expected 74xGxx to cover a multi-symbol library.");

  const auto exported = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "74xGxx",
          .formats = {"disa-xml-dsym"},
          .filename = "74xGxx",
          .space = 2,
      },
      source);
  require(exported.ok, "Expected multi-symbol GSch to DISA XML export success.");
  require(exported.artifacts.size() == source_ir.symbols.size(), "Expected one XML DSYM per symbol.");

  std::size_t source_bytes = 0;
  std::vector<kicad_interop::SymbolCommandBatchFile> batch_files;
  for (const auto& artifact : exported.artifacts) {
    require(artifact.format_id == "disa-xml-dsym", "Expected XML DSYM artifact.");
    source_bytes += artifact.content.size();
    batch_files.push_back({artifact.filename, artifact.content});
  }
  std::sort(batch_files.begin(), batch_files.end(),
            [](const auto& left, const auto& right) { return left.file_name < right.file_name; });

  const auto rebuilt = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "74xGxx-xml-dir",
          .input_format = "disa-xml-dsym",
          .formats = {"kicad-symbol-lib"},
          .batch_files = batch_files,
          .input_directory_name = "74xGxx-xml-dir",
          .source_bytes = source_bytes,
          .space = 2,
      },
      {});
  require(rebuilt.ok, "Expected XML DSYM directory rebuild success.");
  require(rebuilt.artifacts.size() == 1U, "Expected one rebuilt KiCad symbol library.");

  const auto rebuilt_ir = to_symbol_library_ir(parse_library(rebuilt.artifacts.front().content));
  require_symbol_semantics_equal_ignoring_document_metadata(
      source_ir, rebuilt_ir, "Expected 74xGxx XML DSYM directory round-trip to KiCad to preserve symbol semantics.");

  const auto rebuilt_gsch = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "74xGxx-xml-dir",
          .input_format = "disa-xml-dsym",
          .formats = {"gsch-symbol-lib"},
          .batch_files = batch_files,
          .input_directory_name = "74xGxx-xml-dir",
          .source_bytes = source_bytes,
          .space = 2,
      },
      {});
  require(rebuilt_gsch.ok, "Expected XML DSYM directory rebuild to GSch success.");
  require(rebuilt_gsch.artifacts.size() == 1U, "Expected one rebuilt GSch symbol library.");
  const auto rebuilt_gsch_ir = to_symbol_library_ir(parse_library(rebuilt_gsch.artifacts.front().content));
  require_symbol_semantics_equal_ignoring_document_metadata(
      source_ir, rebuilt_gsch_ir,
      "Expected 74xGxx XML DSYM directory round-trip to GSch to preserve symbol semantics.");
}

void round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise() {
  const auto source = read_fixture("4xxx.kicad_sym");
  const auto source_ir = to_symbol_library_ir(parse_library(source));
  require(source_ir.symbols.size() > 1U, "Expected 4xxx to cover a multi-symbol KiCad library.");

  for (const auto* format : {"disa-json-dsym", "disa-xml-dsym"}) {
    const auto exported = kicad_interop::run_symbol_command(
        {
            .command = "convert",
            .input = "4xxx.kicad_sym",
            .input_format = "kicad-symbol-lib",
            .formats = {format},
            .filename = "4xxx",
            .space = 2,
        },
        source);
    require(exported.ok, "Expected 4xxx DISA export success.");
    require(exported.artifacts.size() == source_ir.symbols.size(), "Expected one DSYM per KiCad symbol.");

    std::size_t source_bytes = 0;
    std::vector<kicad_interop::SymbolCommandBatchFile> batch_files;
    for (const auto& artifact : exported.artifacts) {
      source_bytes += artifact.content.size();
      batch_files.push_back({artifact.filename, artifact.content});
    }
    std::sort(batch_files.begin(), batch_files.end(),
              [](const auto& left, const auto& right) { return left.file_name < right.file_name; });

    const auto rebuilt = kicad_interop::run_symbol_command(
        {
            .command = "convert",
            .input = "4xxx-disa-dir",
            .input_format = format,
            .formats = {"kicad-symbol-lib"},
            .compare_source = source,
            .compare_source_name = "4xxx.kicad_sym",
            .batch_files = batch_files,
            .input_directory_name = "4xxx-disa-dir",
            .source_bytes = source_bytes,
            .space = 2,
        },
        {});
    require(rebuilt.ok, "Expected 4xxx directory rebuild compare-source success.");
    const auto rebuilt_ir = to_symbol_library_ir(parse_library(rebuilt.artifacts.front().content));
    require_symbol_semantics_equal_ignoring_document_metadata(
        source_ir, rebuilt_ir, "Expected 4xxx body semantics after DISA directory round-trip.");
  }
}

void blocks_tampered_lossless_json_summary() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto exported = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.kicad_sym",
          .formats = {"disa-json-dsym"},
          .filename = "tlp250",
          .space = 2,
      },
      source);
  require(exported.ok, "Expected DISA JSON export success.");
  std::string tampered = artifact_with_format(exported, "disa-json-dsym").content;
  const std::string needle = "\"Name\": \"TLP250\"";
  const auto position = tampered.find(needle);
  require(position != std::string::npos, "Expected generated JSON symbol name.");
  tampered.replace(position, needle.size(), "\"Name\": \"BROKEN\"");

  const auto result = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tampered.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"kicad-symbol-lib"},
          .compare_source = source,
          .compare_source_name = "tlp250.kicad_sym",
          .space = 2,
      },
      tampered);
  require(!result.ok, "Expected tampered lossless summary to fail.");
  require(has_result_diagnostic_code(result, "LOSSLESS_EXTENSION_MISMATCH"),
          "Expected LOSSLESS_EXTENSION_MISMATCH diagnostic.");
}

void blocks_tampered_lossless_property_summary() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto exported = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.kicad_sym",
          .formats = {"disa-json-dsym"},
          .filename = "tlp250",
          .space = 2,
      },
      source);
  require(exported.ok, "Expected DISA JSON export success.");
  std::string tampered = artifact_with_format(exported, "disa-json-dsym").content;
  const std::string needle = "\"Value\": \"Package_DIP:DIP-8_W7.62mm\"";
  const auto position = tampered.find(needle);
  require(position != std::string::npos, "Expected generated JSON Footprint property.");
  tampered.replace(position, needle.size(), "\"Value\": \"BROKEN\"");

  const auto result = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tampered-property.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"kicad-symbol-lib"},
          .compare_source = source,
          .compare_source_name = "tlp250.kicad_sym",
          .space = 2,
      },
      tampered);
  require(!result.ok, "Expected tampered lossless property summary to fail.");
  require(has_result_diagnostic_code(result, "LOSSLESS_EXTENSION_MISMATCH"),
          "Expected property mismatch to trigger LOSSLESS_EXTENSION_MISMATCH.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(DisaSymbolLossless, RoundTripsKicadThroughDisaJsonAndXmlLosslessly) {
  round_trips_kicad_through_disa_json_and_xml_losslessly();
}
TEST(DisaSymbolLossless, CrossRoundTripsDisaJsonAndXmlWithLosslessSource) {
  cross_round_trips_disa_json_and_xml_with_lossless_source();
}
TEST(DisaSymbolLossless, RoundTripsMultiSymbolGschThroughXmlDsymDirectoryLosslessly) {
  round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly();
}
TEST(DisaSymbolLossless, RoundTripsMultiSymbolKicadThroughDisaDirectoriesWithoutMetadataNoise) {
  round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise();
}
TEST(DisaSymbolLossless, BlocksTamperedLosslessJsonSummary) {
  blocks_tampered_lossless_json_summary();
}
TEST(DisaSymbolLossless, BlocksTamperedLosslessPropertySummary) {
  blocks_tampered_lossless_property_summary();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      round_trips_kicad_through_disa_json_and_xml_losslessly, cross_round_trips_disa_json_and_xml_with_lossless_source,
      round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly,
      round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise,
      blocks_tampered_lossless_json_summary, blocks_tampered_lossless_property_summary);
}
#endif
