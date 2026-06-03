#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>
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

bool has_diagnostic_code(const kicad_interop::DisaSymbolPackage& package, const std::string& code) {
  for (const auto& diagnostic : package.diagnostics) {
    if (diagnostic.code == code && diagnostic.severity == "blocking") return true;
  }
  return false;
}

bool has_result_diagnostic_code(const kicad_interop::CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code && diagnostic.severity == "blocking") return true;
  }
  return false;
}

const kicad_interop::Artifact& artifact_with_format(const kicad_interop::CliResult& result,
                                                    const std::string& format_id) {
  for (const auto& artifact : result.artifacts) {
    if (artifact.format_id == format_id) return artifact;
  }
  throw std::runtime_error("Expected artifact format: " + format_id);
}

void require_symbol_semantics_equal_ignoring_document_metadata(const kicad_interop::SymbolLibraryIR& expected,
                                                              const kicad_interop::SymbolLibraryIR& actual,
                                                              const char* message) {
  // KiCad/GSch 跨格式回转会按目标格式重写根级 generator；这里验证的是符号本体语义，避免把
  // 文档生成器元数据变化误判为 pin、属性或图元丢失。
  kicad_interop::SymbolLibraryIR comparable_expected = expected;
  comparable_expected.generator = actual.generator;
  comparable_expected.generator_version = actual.generator_version;
  const auto changes = kicad_interop::diff_symbol_library_semantics(comparable_expected, actual);
  require(changes.empty(), message);
}

void parses_disa_json_and_xml_fixtures_into_ir() {
  const auto json_package = kicad_interop::parse_disa_symbol_package_json(read_fixture("video_schlib_VCC.json.dsym"));
  require(!kicad_interop::has_blocking_disa_diagnostic(json_package), "Expected valid DISA JSON fixture.");
  require(json_package.format_id == "disa-json-dsym", "Expected DISA JSON format id.");
  const auto json_ir = kicad_interop::to_symbol_library_ir(json_package);
  require(json_ir.symbols.size() == 1U, "Expected JSON fixture symbol.");
  require(json_ir.symbols.front().name == "video_schlib_VCC", "Expected JSON fixture symbol name.");
  require(!json_ir.symbols.front().units.front().pins.empty(), "Expected JSON fixture pin.");

  const auto xml_package = kicad_interop::parse_disa_symbol_package_xml(read_fixture("video_schlib_VCC.xml.dsym"));
  require(!kicad_interop::has_blocking_disa_diagnostic(xml_package), "Expected valid DISA XML fixture.");
  require(xml_package.format_id == "disa-xml-dsym", "Expected DISA XML format id.");
  const auto xml_ir = kicad_interop::to_symbol_library_ir(xml_package);
  require(xml_ir.symbols.size() == 1U, "Expected XML fixture symbol.");
  require(xml_ir.symbols.front().name == "video_schlib_VCC", "Expected XML fixture symbol name.");
  require(!xml_ir.symbols.front().units.front().pins.empty(), "Expected XML fixture pin.");
}

void reports_blocking_disa_input_diagnostics() {
  const auto invalid_json = kicad_interop::parse_disa_symbol_package_json("{");
  require(has_diagnostic_code(invalid_json, "INVALID_JSON"), "Expected INVALID_JSON diagnostic.");

  const auto missing_ref = kicad_interop::parse_disa_symbol_package_json(
      "{\"Symbol\":[{\"ID\":\"s1\",\"Name\":\"X\"}],\"Pin\":[{\"ID\":\"p1\",\"PinName\":\"missing\","
      "\"PinNumber\":\"missing\"}]}");
  require(has_diagnostic_code(missing_ref, "MISSING_OBJECT_REFERENCE"), "Expected missing object reference diagnostic.");

  const auto unsafe_xml = kicad_interop::parse_disa_symbol_package_xml(
      "<?xml version=\"1.0\"?><!DOCTYPE root><root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"/>");
  require(has_diagnostic_code(unsafe_xml, "XML_UNSAFE_CONSTRUCT"), "Expected unsafe XML diagnostic.");

  const auto namespace_mismatch = kicad_interop::parse_disa_symbol_package_xml("<root xmlns=\"urn:wrong\"></root>");
  require(has_diagnostic_code(namespace_mismatch, "XML_NAMESPACE_MISMATCH"), "Expected namespace mismatch diagnostic.");
}

void exports_disa_artifacts_and_reparses_them() {
  const auto ast = parse_library(read_fixture("tlp250.kicad_sym"));
  const auto ir = kicad_interop::to_symbol_library_ir(ast);
  const auto exported = kicad_interop::export_symbol_artifacts(
      ast, ir, {.formats = {"disa-json-dsym", "disa-xml-dsym"}, .filename = "tlp250"});
  require(exported.ok, "Expected DISA export success.");
  require(exported.artifacts.size() == 2U, "Expected JSON and XML DSYM artifacts.");
  require(exported.artifacts[0].filename == "tlp250.json.dsym", "Expected JSON DSYM filename.");
  require(exported.artifacts[1].filename == "tlp250.xml.dsym", "Expected XML DSYM filename.");

  const auto json_package = kicad_interop::parse_disa_symbol_package_json(exported.artifacts[0].content);
  require(!kicad_interop::has_blocking_disa_diagnostic(json_package), "Expected generated JSON to reparse.");
  const auto json_ir = kicad_interop::to_symbol_library_ir(json_package);
  require(!json_ir.symbols.front().units.front().pins.empty(), "Expected generated JSON to preserve pins.");
  const auto xml_package = kicad_interop::parse_disa_symbol_package_xml(exported.artifacts[1].content);
  require(!kicad_interop::has_blocking_disa_diagnostic(xml_package), "Expected generated XML to reparse.");
  const auto xml_ir = kicad_interop::to_symbol_library_ir(xml_package);
  require(!xml_ir.symbols.front().units.front().pins.empty(), "Expected generated XML to preserve pins.");
}

void blocks_empty_disa_export() {
  const kicad_interop::SymbolLibraryAst ast;
  const kicad_interop::SymbolLibraryIR ir;
  const auto exported = kicad_interop::export_symbol_artifacts(ast, ir, {.formats = {"disa-json-dsym"}});
  require(!exported.ok, "Expected empty DISA export failure.");
  require(!exported.diagnostics.empty(), "Expected empty export diagnostic.");
  require(exported.diagnostics.front().code == "EMPTY_SYMBOL_LIBRARY", "Expected EMPTY_SYMBOL_LIBRARY code.");
}

void routes_cli_disa_convert_to_symbol_ir_json() {
  const kicad_interop::SymbolCommandRequest request{
      .command = "convert",
      .input = "video_schlib_VCC.json.dsym",
      .input_format = "disa-json-dsym",
      .formats = {"symbol-ir-json"},
      .filename = "video_schlib_VCC",
      .space = 2,
  };
  const auto result = kicad_interop::run_symbol_command(request, read_fixture("video_schlib_VCC.json.dsym"));
  require(result.ok, "Expected DISA CLI convert success.");
  require(result.format_id == "disa-json-dsym", "Expected DISA input format id.");
  require(result.metrics.symbol_definition_count == 1U, "Expected DISA symbol metric.");
  require(result.diagnostics.empty(), "Expected semantic DISA route without baseline warning.");
  require(result.artifacts.size() == 1U, "Expected symbol IR artifact.");
  require(result.artifacts.front().content.find("video_schlib_VCC") != std::string::npos,
          "Expected symbol name in artifact.");
}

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
  const auto exported = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"disa-json-dsym", "disa-xml-dsym"},
      .filename = "tlp250",
      .space = 2,
  }, source);
  require(exported.ok, "Expected initial DISA export success.");
  const auto& json = artifact_with_format(exported, "disa-json-dsym").content;
  const auto& xml = artifact_with_format(exported, "disa-xml-dsym").content;

  const auto xml_from_json = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.json.dsym",
      .input_format = "disa-json-dsym",
      .formats = {"disa-xml-dsym"},
      .filename = "tlp250-from-json",
      .space = 2,
  }, json);
  require(xml_from_json.ok, "Expected DISA JSON to XML success.");
  const auto xml_to_kicad = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250-from-json.xml.dsym",
      .input_format = "disa-xml-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  }, artifact_with_format(xml_from_json, "disa-xml-dsym").content);
  require(xml_to_kicad.ok, "Expected DISA JSON to XML to KiCad compare-source success.");

  const auto json_from_xml = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.xml.dsym",
      .input_format = "disa-xml-dsym",
      .formats = {"disa-json-dsym"},
      .filename = "tlp250-from-xml",
      .space = 2,
  }, xml);
  require(json_from_xml.ok, "Expected DISA XML to JSON success.");
  const auto json_to_kicad = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250-from-xml.json.dsym",
      .input_format = "disa-json-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  }, artifact_with_format(json_from_xml, "disa-json-dsym").content);
  require(json_to_kicad.ok, "Expected DISA XML to JSON to KiCad compare-source success.");
}

void round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly() {
  const auto source = read_fixture("74xGxx");
  const auto source_ir = to_symbol_library_ir(parse_library(source));
  require(source_ir.symbols.size() > 1U, "Expected 74xGxx to cover a multi-symbol library.");

  const auto exported = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "74xGxx",
      .formats = {"disa-xml-dsym"},
      .filename = "74xGxx",
      .space = 2,
  }, source);
  require(exported.ok, "Expected multi-symbol GSch to DISA XML export success.");
  require(exported.artifacts.size() == source_ir.symbols.size(), "Expected one XML DSYM per symbol.");

  std::size_t source_bytes = 0;
  std::vector<kicad_interop::SymbolCommandBatchFile> batch_files;
  for (const auto& artifact : exported.artifacts) {
    require(artifact.format_id == "disa-xml-dsym", "Expected XML DSYM artifact.");
    source_bytes += artifact.content.size();
    batch_files.push_back({artifact.filename, artifact.content});
  }
  std::sort(batch_files.begin(), batch_files.end(), [](const auto& left, const auto& right) {
    return left.file_name < right.file_name;
  });

  const auto rebuilt = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "74xGxx-xml-dir",
      .input_format = "disa-xml-dsym",
      .formats = {"kicad-symbol-lib"},
      .batch_files = batch_files,
      .input_directory_name = "74xGxx-xml-dir",
      .source_bytes = source_bytes,
      .space = 2,
  }, {});
  require(rebuilt.ok, "Expected XML DSYM directory rebuild success.");
  require(rebuilt.artifacts.size() == 1U, "Expected one rebuilt KiCad symbol library.");

  const auto rebuilt_ir = to_symbol_library_ir(parse_library(rebuilt.artifacts.front().content));
  require_symbol_semantics_equal_ignoring_document_metadata(
      source_ir, rebuilt_ir, "Expected 74xGxx XML DSYM directory round-trip to KiCad to preserve symbol semantics.");

  const auto rebuilt_gsch = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "74xGxx-xml-dir",
      .input_format = "disa-xml-dsym",
      .formats = {"gsch-symbol-lib"},
      .batch_files = batch_files,
      .input_directory_name = "74xGxx-xml-dir",
      .source_bytes = source_bytes,
      .space = 2,
  }, {});
  require(rebuilt_gsch.ok, "Expected XML DSYM directory rebuild to GSch success.");
  require(rebuilt_gsch.artifacts.size() == 1U, "Expected one rebuilt GSch symbol library.");
  const auto rebuilt_gsch_ir = to_symbol_library_ir(parse_library(rebuilt_gsch.artifacts.front().content));
  require_symbol_semantics_equal_ignoring_document_metadata(
      source_ir, rebuilt_gsch_ir, "Expected 74xGxx XML DSYM directory round-trip to GSch to preserve symbol semantics.");
}

void blocks_tampered_lossless_json_summary() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto exported = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"disa-json-dsym"},
      .filename = "tlp250",
      .space = 2,
  }, source);
  require(exported.ok, "Expected DISA JSON export success.");
  std::string tampered = artifact_with_format(exported, "disa-json-dsym").content;
  const std::string needle = "\"Name\": \"TLP250\"";
  const auto position = tampered.find(needle);
  require(position != std::string::npos, "Expected generated JSON symbol name.");
  tampered.replace(position, needle.size(), "\"Name\": \"BROKEN\"");

  const auto result = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tampered.json.dsym",
      .input_format = "disa-json-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  }, tampered);
  require(!result.ok, "Expected tampered lossless summary to fail.");
  require(has_result_diagnostic_code(result, "LOSSLESS_EXTENSION_MISMATCH"),
          "Expected LOSSLESS_EXTENSION_MISMATCH diagnostic.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(DisaSymbol, ParsesDisaJsonAndXmlFixturesIntoIr) { parses_disa_json_and_xml_fixtures_into_ir(); }
TEST(DisaSymbol, ReportsBlockingDisaInputDiagnostics) { reports_blocking_disa_input_diagnostics(); }
TEST(DisaSymbol, ExportsDisaArtifactsAndReparsesThem) { exports_disa_artifacts_and_reparses_them(); }
TEST(DisaSymbol, BlocksEmptyDisaExport) { blocks_empty_disa_export(); }
TEST(DisaSymbol, RoutesCliDisaConvertToSymbolIrJson) { routes_cli_disa_convert_to_symbol_ir_json(); }
TEST(DisaSymbol, RoundTripsKicadThroughDisaJsonAndXmlLosslessly) {
  round_trips_kicad_through_disa_json_and_xml_losslessly();
}
TEST(DisaSymbol, CrossRoundTripsDisaJsonAndXmlWithLosslessSource) {
  cross_round_trips_disa_json_and_xml_with_lossless_source();
}
TEST(DisaSymbol, RoundTripsMultiSymbolGschThroughXmlDsymDirectoryLosslessly) {
  round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly();
}
TEST(DisaSymbol, BlocksTamperedLosslessJsonSummary) { blocks_tampered_lossless_json_summary(); }
#else
int main() {
  try {
    parses_disa_json_and_xml_fixtures_into_ir();
    reports_blocking_disa_input_diagnostics();
    exports_disa_artifacts_and_reparses_them();
    blocks_empty_disa_export();
    routes_cli_disa_convert_to_symbol_ir_json();
    round_trips_kicad_through_disa_json_and_xml_losslessly();
    cross_round_trips_disa_json_and_xml_with_lossless_source();
    round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly();
    blocks_tampered_lossless_json_summary();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}
#endif
