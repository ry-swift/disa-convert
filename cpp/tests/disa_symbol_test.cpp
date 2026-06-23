#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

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

std::size_t pin_count(const kicad_interop::SymbolIR& symbol) {
  std::size_t count = 0;
  for (const auto& unit : symbol.units) count += unit.pins.size();
  return count;
}

const kicad_interop::SymbolUnitIR* find_unit(const kicad_interop::SymbolIR& symbol, const std::string& name) {
  for (const auto& unit : symbol.units) {
    if (unit.name == name) return &unit;
  }
  return nullptr;
}

bool has_property(const kicad_interop::SymbolIR& symbol, const std::string& key, const std::string& value) {
  for (const auto& property : symbol.properties) {
    if (property.key == key && property.value == value) return true;
  }
  return false;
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
  const auto* json_graphics = find_unit(json_ir.symbols.front(), "video_schlib_VCC_0_1");
  const auto* json_pins = find_unit(json_ir.symbols.front(), "video_schlib_VCC_1_1");
  require(json_graphics != nullptr, "Expected JSON fixture synthesized common graphics unit.");
  require(json_pins != nullptr, "Expected JSON fixture synthesized pin unit.");
  require(!json_pins->pins.empty(), "Expected JSON fixture pin.");
  require(json_ir.symbols.front().pin_names && json_ir.symbols.front().pin_names->offset &&
              *json_ir.symbols.front().pin_names->offset > 1.015 && *json_ir.symbols.front().pin_names->offset < 1.017,
          "Expected DISA pin_names offset.");
  require(json_graphics->graphics.size() == 2U, "Expected JSON fixture graphics.");
  require(json_pins->pins.front().name_effects && json_pins->pins.front().name_effects->font &&
              json_pins->pins.front().name_effects->font->size &&
              json_pins->pins.front().name_effects->font->size->x > 1.015 &&
              json_pins->pins.front().name_effects->font->size->x < 1.017,
          "Expected DISA pin name font size.");
  require(has_property(json_ir.symbols.front(), "Reference", "U"), "Expected synthesized Reference property.");
  require(has_property(json_ir.symbols.front(), "Value", "video_schlib_VCC"), "Expected synthesized Value property.");
  require(has_property(json_ir.symbols.front(), "Footprint", ""), "Expected synthesized Footprint property.");
  require(has_property(json_ir.symbols.front(), "Datasheet", ""), "Expected synthesized Datasheet property.");

  const auto xml_package = kicad_interop::parse_disa_symbol_package_xml(read_fixture("video_schlib_VCC.xml.dsym"));
  require(!kicad_interop::has_blocking_disa_diagnostic(xml_package), "Expected valid DISA XML fixture.");
  require(xml_package.format_id == "disa-xml-dsym", "Expected DISA XML format id.");
  const auto xml_ir = kicad_interop::to_symbol_library_ir(xml_package);
  require(xml_ir.symbols.size() == 1U, "Expected XML fixture symbol.");
  require(xml_ir.symbols.front().name == "video_schlib_VCC", "Expected XML fixture symbol name.");
  const auto* xml_graphics = find_unit(xml_ir.symbols.front(), "video_schlib_VCC_0_1");
  const auto* xml_pins = find_unit(xml_ir.symbols.front(), "video_schlib_VCC_1_1");
  require(xml_graphics != nullptr, "Expected XML fixture synthesized common graphics unit.");
  require(xml_pins != nullptr, "Expected XML fixture synthesized pin unit.");
  require(!xml_pins->pins.empty(), "Expected XML fixture pin.");
  require(xml_graphics->graphics.size() == 2U, "Expected XML fixture graphics.");
}

void reports_blocking_disa_input_diagnostics() {
  const auto invalid_json = kicad_interop::parse_disa_symbol_package_json("{");
  require(has_diagnostic_code(invalid_json, "INVALID_JSON"), "Expected INVALID_JSON diagnostic.");

  const auto missing_ref = kicad_interop::parse_disa_symbol_package_json(
      "{\"Symbol\":[{\"ID\":\"s1\",\"Name\":\"X\"}],\"Pin\":[{\"ID\":\"p1\",\"PinName\":\"missing\","
      "\"PinNumber\":\"missing\"}]}");
  require(has_diagnostic_code(missing_ref, "MISSING_OBJECT_REFERENCE"),
          "Expected missing object reference diagnostic.");

  const auto unsafe_xml = kicad_interop::parse_disa_symbol_package_xml(
      "<?xml version=\"1.0\"?><!DOCTYPE root><root "
      "xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"/>");
  require(has_diagnostic_code(unsafe_xml, "XML_UNSAFE_CONSTRUCT"), "Expected unsafe XML diagnostic.");

  const auto namespace_mismatch = kicad_interop::parse_disa_symbol_package_xml("<root xmlns=\"urn:wrong\"></root>");
  require(has_diagnostic_code(namespace_mismatch, "XML_NAMESPACE_MISMATCH"), "Expected namespace mismatch diagnostic.");

  const auto unterminated_comment = kicad_interop::parse_disa_symbol_package_json(
      "{\"Symbol\":[{\"ID\":\"s1\",\"Name\":\"X\",\"SubPart\":[{\"Name\":\"1\",\"Shapes\":[]}]}]} /* bad");
  require(has_diagnostic_code(unterminated_comment, "INVALID_JSON"),
          "Expected unterminated JSON block comment diagnostic.");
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
  require(pin_count(json_ir.symbols.front()) > 0U, "Expected generated JSON to preserve pins.");
  const auto xml_package = kicad_interop::parse_disa_symbol_package_xml(exported.artifacts[1].content);
  require(!kicad_interop::has_blocking_disa_diagnostic(xml_package), "Expected generated XML to reparse.");
  const auto xml_ir = kicad_interop::to_symbol_library_ir(xml_package);
  require(pin_count(xml_ir.symbols.front()) > 0U, "Expected generated XML to preserve pins.");
}

void preserves_disa_symbol_native_semantics() {
  const std::string source = R"({
    "Rectangle": [{"ID": "r1", "Position": {"X": -1, "Y": 1}, "Width": 2, "Height": 2, "Rotation": 0}],
    "Circle2D": [{"ID": "c1", "CenterPoint": {"X": 3, "Y": 4}, "Radius": 1.5}],
    "LineSegment2D": [
      {"ID": "l1", "StartPoint": {"X": 0, "Y": 0}, "EndPoint": {"X": 1, "Y": 0}},
      {"ID": "l2", "StartPoint": {"X": 1, "Y": 0}, "EndPoint": {"X": 1, "Y": 1}}
    ],
    "Polycurve2D": [{"ID": "pc1", "Curve": ["l1", "l2"]}],
    "Arc2D": [{"ID": "a1", "CenterPoint": {"X": 0, "Y": 0}, "Radius": 2, "StartAngle": 0, "EndAngle": 1.5707963267948966}],
    "FontDefinition": [{"ID": "f1", "FontFamily": "Arial", "Italic": false, "Weight": 0}],
    "Text2D": [
      {"ID": "tn", "FontDefinition": "f1", "FontSize": 0.508, "OriginPoint": {"X": 0, "Y": 0}, "Rotation": 0, "Text": "A0"},
      {"ID": "tno", "FontDefinition": "f1", "FontSize": 0.508, "OriginPoint": {"X": 0, "Y": 0}, "Rotation": 0, "Text": "1"},
      {"ID": "tp", "FontDefinition": "f1", "FontSize": 0.762, "OriginPoint": {"X": 2, "Y": 3}, "Rotation": 0, "Text": "ACME"},
      {"ID": "tt", "FontDefinition": "f1", "FontSize": 1.3, "OriginPoint": {"X": 5, "Y": 6}, "Rotation": 0, "Text": "GRID"}
    ],
    "SymbolText": [{"ID": "st", "Text": "tt"}],
    "SymbolAttribute": [
      {"ID": "an", "Key": "Pin Name", "Text": "tn", "Value": "A0", "ValueVisible": true},
      {"ID": "ano", "Key": "Pin Number", "Text": "tno", "Value": "1", "ValueVisible": true},
      {"ID": "ap", "Key": "Manufacturer", "Text": "tp", "Value": "ACME", "ValueVisible": true}
    ],
    "SymbolShape": [
      {"ID": "sr", "Shape": "r1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"},
      {"ID": "sc", "Shape": "c1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"},
      {"ID": "sp", "Shape": "pc1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"},
      {"ID": "sa", "Shape": "a1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"}
    ],
    "Pin": [{"ID": "p1", "ElectricalType": "OpenCollector", "Location": {"X": -2, "Y": 0}, "PinLength": 2.54, "PinName": "an", "PinNumber": "ano", "PinVisible": true, "Rotation": 0}],
    "Symbol": [{"ID": "s1", "Name": "SIM4X32", "SubPart": [{"Name": "SIM4X32_0_1", "Shapes": ["sr", "sc", "sp", "sa", "st", "p1"]}]}]
  })";
  const auto package = kicad_interop::parse_disa_symbol_package_json(source);
  require(!kicad_interop::has_blocking_disa_diagnostic(package), "Expected rich DISA JSON to parse.");
  const auto ir = kicad_interop::to_symbol_library_ir(package);
  const auto& symbol = ir.symbols.front();
  require(symbol.units.front().name == "SIM4X32_0_1", "Expected SubPart name to become unit name.");
  require(has_property(symbol, "Reference", "U"), "Expected synthesized Reference property.");
  require(has_property(symbol, "Value", "SIM4X32"), "Expected synthesized Value property.");
  require(has_property(symbol, "Footprint", ""), "Expected synthesized Footprint property.");
  require(has_property(symbol, "Datasheet", ""), "Expected synthesized Datasheet property.");
  require(has_property(symbol, "Manufacturer", "ACME"), "Expected non-pin SymbolAttribute property.");
  require(symbol.units.front().graphics.size() == 5U, "Expected rectangle/circle/polyline/arc/text graphics.");
  require(symbol.units.front().graphics[0].kind == "rectangle", "Expected rectangle graphic.");
  require(symbol.units.front().graphics[1].kind == "circle", "Expected circle graphic.");
  require(symbol.units.front().graphics[2].kind == "polyline", "Expected polyline graphic.");
  require(symbol.units.front().graphics[3].kind == "arc", "Expected arc graphic.");
  require(symbol.units.front().graphics[4].kind == "text" && symbol.units.front().graphics[4].ast.value &&
              *symbol.units.front().graphics[4].ast.value == "GRID",
          "Expected SymbolText graphic.");
  require(symbol.units.front().pins.front().electrical_type == "open_collector",
          "Expected OpenCollector electrical type.");
  require(symbol.units.front().pins.front().name_effects && symbol.units.front().pins.front().name_effects->font &&
              symbol.units.front().pins.front().name_effects->font->size &&
              symbol.units.front().pins.front().name_effects->font->size->x > 1.015 &&
              symbol.units.front().pins.front().name_effects->font->size->x < 1.017,
          "Expected pin name effects from Text2D FontSize.");

  const auto json_roundtrip = kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_json(
      kicad_interop::serialize_disa_symbol_package_json(symbol, 2, false)));
  require(kicad_interop::diff_symbol_library_semantics(ir, json_roundtrip).empty(),
          "Expected DISA JSON native subset to round-trip.");

  const auto xml_roundtrip = kicad_interop::to_symbol_library_ir(
      kicad_interop::parse_disa_symbol_package_xml(kicad_interop::serialize_disa_symbol_package_xml(symbol, false)));
  require(kicad_interop::diff_symbol_library_semantics(ir, xml_roundtrip).empty(),
          "Expected DISA XML native subset to round-trip.");
}

void escapes_control_characters_for_gsch_and_blocks_kicad_export() {
  const std::string source = R"({"Symbol":[{"ID":"s1","Name":"CTRL\u0001SYM","SubPart":[{"Name":"1","Shapes":[]}]}]})";
  const auto gsch = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "control.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"gsch-symbol-lib"},
          .filename = "control",
          .space = 2,
      },
      source);
  require(gsch.ok, "Expected GSch export to preserve escaped control character.");
  const auto& content = gsch.artifacts.front().content;
  require(content.find('\x01') == std::string::npos, "GSch output must not contain raw SOH.");
  require(content.find("\\x01") != std::string::npos, "Expected reversible SOH escape.");
  const auto reparsed = kicad_interop::to_symbol_library_ir(parse_library(content));
  require(reparsed.symbols.front().name == std::string("CTRL") + std::string(1, '\x01') + "SYM",
          "Expected escaped GSch control character to round-trip.");

  const auto kicad = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "control.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"kicad-symbol-lib"},
          .filename = "control",
          .space = 2,
      },
      source);
  require(!kicad.ok, "Expected KiCad export to block unsupported control character.");
  require(has_result_diagnostic_code(kicad, "UNSUPPORTED_CONTROL_CHARACTER"), "Expected control character diagnostic.");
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

  const auto kicad = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "video_schlib_VCC.json.dsym",
          .input_format = "disa-json-dsym",
          .formats = {"kicad-symbol-lib", "gsch-symbol-lib"},
          .filename = "video_schlib_VCC",
          .space = 2,
      },
      read_fixture("video_schlib_VCC.json.dsym"));
  require(kicad.ok, "Expected DISA CLI convert to KiCad/GSch success.");
  require(kicad.artifacts[0].content.find("kicad_interop_lossless") == std::string::npos,
          "Expected KiCad output not to embed DISA lossless extension.");
  require(kicad.artifacts[1].content.find("kicad_interop_lossless") == std::string::npos,
          "Expected GSch output not to embed DISA lossless extension.");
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
TEST(DisaSymbol, ParsesDisaJsonAndXmlFixturesIntoIr) {
  parses_disa_json_and_xml_fixtures_into_ir();
}
TEST(DisaSymbol, ReportsBlockingDisaInputDiagnostics) {
  reports_blocking_disa_input_diagnostics();
}
TEST(DisaSymbol, ExportsDisaArtifactsAndReparsesThem) {
  exports_disa_artifacts_and_reparses_them();
}
TEST(DisaSymbol, PreservesDisaSymbolNativeSemantics) {
  preserves_disa_symbol_native_semantics();
}
TEST(DisaSymbol, EscapesControlCharactersForGschAndBlocksKicadExport) {
  escapes_control_characters_for_gsch_and_blocks_kicad_export();
}
TEST(DisaSymbol, BlocksEmptyDisaExport) {
  blocks_empty_disa_export();
}
TEST(DisaSymbol, RoutesCliDisaConvertToSymbolIrJson) {
  routes_cli_disa_convert_to_symbol_ir_json();
}
TEST(DisaSymbol, RoundTripsKicadThroughDisaJsonAndXmlLosslessly) {
  round_trips_kicad_through_disa_json_and_xml_losslessly();
}
TEST(DisaSymbol, CrossRoundTripsDisaJsonAndXmlWithLosslessSource) {
  cross_round_trips_disa_json_and_xml_with_lossless_source();
}
TEST(DisaSymbol, RoundTripsMultiSymbolGschThroughXmlDsymDirectoryLosslessly) {
  round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly();
}
TEST(DisaSymbol, RoundTripsMultiSymbolKicadThroughDisaDirectoriesWithoutMetadataNoise) {
  round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise();
}
TEST(DisaSymbol, BlocksTamperedLosslessJsonSummary) {
  blocks_tampered_lossless_json_summary();
}
TEST(DisaSymbol, BlocksTamperedLosslessPropertySummary) {
  blocks_tampered_lossless_property_summary();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      parses_disa_json_and_xml_fixtures_into_ir, reports_blocking_disa_input_diagnostics,
      exports_disa_artifacts_and_reparses_them, preserves_disa_symbol_native_semantics,
      escapes_control_characters_for_gsch_and_blocks_kicad_export, blocks_empty_disa_export,
      routes_cli_disa_convert_to_symbol_ir_json, round_trips_kicad_through_disa_json_and_xml_losslessly,
      cross_round_trips_disa_json_and_xml_with_lossless_source,
      round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly,
      round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise,
      blocks_tampered_lossless_json_summary, blocks_tampered_lossless_property_summary);
}
#endif
