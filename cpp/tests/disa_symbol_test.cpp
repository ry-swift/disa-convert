#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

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

const kicad_interop::PropertyIR* find_property(const kicad_interop::SymbolIR& symbol, const std::string& key) {
  for (const auto& property : symbol.properties) {
    if (property.key == key) return &property;
  }
  return nullptr;
}

bool near(double actual, double expected) {
  return std::abs(actual - expected) < 1e-9;
}

double required_font_size(const kicad_interop::PropertyIR* property) {
  require(property != nullptr, "Expected property.");
  require(property->effects && property->effects->font && property->effects->font->size,
          "Expected property font size.");
  return property->effects->font->size->x;
}

bool has_pin_text_location(const kicad_interop::SymbolLibraryIR& library) {
  for (const auto& symbol : library.symbols) {
    for (const auto& unit : symbol.units) {
      for (const auto& pin : unit.pins) {
        if (pin.name_at || pin.number_at) return true;
      }
    }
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

kicad_interop::SymbolLibraryIR gsch_supported_projection(kicad_interop::SymbolLibraryIR library) {
  for (auto& symbol : library.symbols) {
    symbol.disa_metadata.reset();
    for (auto& unit : symbol.units) {
      for (auto& pin : unit.pins) {
        pin.name_at.reset();
        pin.number_at.reset();
      }
    }
  }
  return library;
}

void require_gsch_supported_semantics_equal(const kicad_interop::SymbolLibraryIR& expected,
                                            const kicad_interop::SymbolLibraryIR& actual, const char* message) {
  auto comparable_expected = gsch_supported_projection(expected);
  auto comparable_actual = gsch_supported_projection(actual);
  comparable_expected.generator = comparable_actual.generator;
  comparable_expected.generator_version = comparable_actual.generator_version;
  const auto changes = kicad_interop::diff_symbol_library_semantics(comparable_expected, comparable_actual);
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
              json_pins->pins.front().name_effects->font->size->x > 0.507 &&
              json_pins->pins.front().name_effects->font->size->x < 0.509,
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
      {"ID": "sr", "Shape": "r1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "Solid"},
      {"ID": "sc", "Shape": "c1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"},
      {"ID": "sp", "Shape": "pc1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"},
      {"ID": "sa", "Shape": "a1", "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"}
    ],
    "Pin": [{"ID": "p1", "ElectricalType": "OpenCollector", "Location": {"X": -2, "Y": 0}, "PinLength": 2.54, "PinName": "an", "PinNumber": "ano", "PinVisible": true, "Rotation": 0}],
    "Symbol": [{
      "ID": "s1",
      "IsHomogeneous": false,
      "Name": "SIM4X32",
      "Purpose": "Component",
      "SubPart": [{"Name": "SIM4X32_0_1", "Shapes": ["sr", "sc", "sp", "sa", "st", "p1"]}],
      "Tolerance": [{"IsZero": true, "LimitsValue": 1e-8, "ToleranceType": "DistanceTolerance"}]
    }]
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
  require(symbol.units.front().graphics[0].ast.fill && symbol.units.front().graphics[0].ast.fill->type &&
              *symbol.units.front().graphics[0].ast.fill->type == "outline",
          "Expected DISA Solid fill to become KiCad outline fill.");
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
              symbol.units.front().pins.front().name_effects->font->size->x > 0.507 &&
              symbol.units.front().pins.front().name_effects->font->size->x < 0.509,
          "Expected pin name effects from Text2D FontSize.");

  const auto json_dsym = kicad_interop::serialize_disa_symbol_package_json(symbol, 2, false);
  require(json_dsym.find("IsHomogeneous") != std::string::npos, "Expected explicit DISA IsHomogeneous to be preserved.");
  require(json_dsym.find("Purpose") != std::string::npos, "Expected explicit DISA Purpose to be preserved.");
  require(json_dsym.find("Tolerance") != std::string::npos, "Expected explicit DISA Tolerance to be preserved.");
  require(json_dsym.find("\"FillStyle\": \"Solid\"") != std::string::npos,
          "Expected KiCad outline fill to be written back as DISA Solid.");
  const auto json_roundtrip =
      kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_json(json_dsym));
  require(kicad_interop::diff_symbol_library_semantics(ir, json_roundtrip).empty(),
          "Expected DISA JSON native subset to round-trip.");

  const auto xml_dsym = kicad_interop::serialize_disa_symbol_package_xml(symbol, false);
  require(xml_dsym.find("IsHomogeneous") != std::string::npos, "Expected explicit XML IsHomogeneous to be preserved.");
  require(xml_dsym.find("Purpose") != std::string::npos, "Expected explicit XML Purpose to be preserved.");
  require(xml_dsym.find("Tolerance") != std::string::npos, "Expected explicit XML Tolerance to be preserved.");
  require(xml_dsym.find("<FillStyle>Solid</FillStyle>") != std::string::npos,
          "Expected XML DISA export to keep Solid fill spelling.");
  const auto xml_roundtrip =
      kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_xml(xml_dsym));
  require(kicad_interop::diff_symbol_library_semantics(ir, xml_roundtrip).empty(),
          "Expected DISA XML native subset to round-trip.");
}

void preserves_sim4x32_disa_display_semantics() {
  const std::string source = R"({
    "Rectangle": [
      {"ID": "r1", "Position": {"X": -12.7, "Y": 48.26}, "Width": 25.4, "Height": 96.52, "Rotation": 0}
    ],
    "FontDefinition": [{"ID": "f1", "FontFamily": "Arial", "Italic": false, "Weight": 0}],
    "Text2D": [
      {"ID": "ta", "FontDefinition": "f1", "FontSize": 1.524, "OriginPoint": {"X": -17.78, "Y": 45.72}, "Rotation": 0, "Text": "A0"},
      {"ID": "t1", "FontDefinition": "f1", "FontSize": 1.524, "OriginPoint": {"X": -13.97, "Y": 45.72}, "Rotation": 0, "Text": "1"},
      {"ID": "tnc", "FontDefinition": "f1", "FontSize": 1.524, "OriginPoint": {"X": 13.97, "Y": 0}, "Rotation": 0, "Text": "NC"},
      {"ID": "t11", "FontDefinition": "f1", "FontSize": 1.524, "OriginPoint": {"X": 17.78, "Y": 0}, "Rotation": 0, "Text": "11"}
    ],
    "SymbolAttribute": [
      {"ID": "an", "Key": "Pin Name", "Text": "ta", "Value": "A0", "ValueVisible": true},
      {"ID": "ano", "Key": "Pin Number", "Text": "t1", "Value": "1", "ValueVisible": true},
      {"ID": "nc", "Key": "Pin Name", "Text": "tnc", "Value": "NC", "ValueVisible": true},
      {"ID": "nco", "Key": "Pin Number", "Text": "t11", "Value": "11", "ValueVisible": true}
    ],
    "SymbolShape": [
      {"ID": "sr", "Shape": "r1", "LineVisible": false, "LineWidth": 0.254, "LineStyle": "Solid", "FillStyle": "None"}
    ],
    "Pin": [
      {"ID": "p1", "ElectricalType": "Input", "PinShape": "Dot", "Location": {"X": -20.32, "Y": 45.72}, "PinLength": 2.54, "PinName": "an", "PinNumber": "ano", "PinVisible": true, "Rotation": 0},
      {"ID": "p2", "ElectricalType": "Undefined", "PinShape": "Line", "Location": {"X": 20.32, "Y": 0}, "PinLength": 2.54, "PinName": "nc", "PinNumber": "nco", "PinVisible": true, "Rotation": 3.141592653589793}
    ],
    "Symbol": [{"ID": "s1", "Name": "SIM4X32", "SubPart": [{"Name": "1", "Shapes": ["sr", "p1", "p2"]}]}]
  })";
  const auto package = kicad_interop::parse_disa_symbol_package_json(source);
  require(!kicad_interop::has_blocking_disa_diagnostic(package), "Expected SIM4X32-style DISA JSON to parse.");
  const auto ir = kicad_interop::to_symbol_library_ir(package);
  const auto& symbol = ir.symbols.front();
  const auto* graphics = find_unit(symbol, "SIM4X32_0_1");
  const auto* pins = find_unit(symbol, "SIM4X32_1_1");
  require(graphics != nullptr && graphics->graphics.size() == 1U, "Expected synthesized graphics unit.");
  require(pins != nullptr && pins->pins.size() == 2U, "Expected synthesized pin unit.");

  const auto& rectangle = graphics->graphics.front().ast;
  require(rectangle.start && near(rectangle.start->y, -48.26), "Expected rectangle start y from DISA height.");
  require(rectangle.end && near(rectangle.end->y, 48.26), "Expected rectangle end y to match DISA position.");
  require(rectangle.stroke && rectangle.stroke->width && near(*rectangle.stroke->width, 0.0),
          "Expected LineVisible=false to become zero KiCad stroke width.");
  require(rectangle.stroke->visible == false, "Expected LineVisible=false to be retained in IR.");

  const auto& inverted = pins->pins[0];
  require(inverted.electrical_type == "input", "Expected DISA Input pin.");
  require(inverted.graphic_style == "inverted", "Expected PinShape=Dot to become KiCad inverted pin.");
  require(inverted.name_effects && inverted.name_effects->font && inverted.name_effects->font->size &&
              near(inverted.name_effects->font->size->x, 1.524),
          "Expected DISA FontSize to remain unscaled.");
  require(inverted.name_at && near(inverted.name_at->x, -17.78) && near(inverted.name_at->y, 45.72),
          "Expected pin name Text2D origin to be retained.");

  const auto& no_connect = pins->pins[1];
  require(no_connect.electrical_type == "no_connect", "Expected Undefined NC pin to become KiCad no_connect.");
  require(no_connect.graphic_style == "line", "Expected NC pin to keep line shape.");
  require(no_connect.number_at && near(no_connect.number_at->x, 17.78) && near(no_connect.number_at->y, 0.0),
          "Expected pin number Text2D origin to be retained.");

  const auto* reference = find_property(symbol, "Reference");
  const auto* value = find_property(symbol, "Value");
  const auto* footprint = find_property(symbol, "Footprint");
  const auto* datasheet = find_property(symbol, "Datasheet");
  require(reference && reference->at && reference->effects && reference->effects->font &&
              reference->effects->font->size && near(reference->at->y, 49.53) &&
              near(reference->effects->font->size->x, 1.27),
          "Expected synthesized Reference property to include at/effects.");
  require(value && value->at && value->effects && value->effects->font && value->effects->font->size &&
              near(value->at->y, -49.53) && near(value->effects->font->size->x, 1.778),
          "Expected synthesized Value property to include at/effects.");
  require(near(required_font_size(footprint), 1.524), "Expected synthesized Footprint font size.");
  require(near(required_font_size(datasheet), 1.524), "Expected synthesized Datasheet font size.");

  const auto kicad = kicad_interop::serialize_kicad_symbol_library_from_ir(ir, false);
  require(kicad.find("(italic no)") == std::string::npos, "Expected KiCad output to omit default italic=no.");
  require(kicad.find("(face \"Arial\")") == std::string::npos, "Expected KiCad output to omit default Arial face.");
  require(kicad.find("(start -12.7 -48.26)") != std::string::npos, "Expected KiCad output rectangle start y.");
  require(kicad.find("(end 12.7 48.26)") != std::string::npos, "Expected KiCad output rectangle end y.");
  require(kicad.find("(size 1.778 1.778)") != std::string::npos, "Expected KiCad output Value font size.");
  require(kicad.find("(size 1.524 1.524)") != std::string::npos,
          "Expected KiCad output hidden property or pin font size.");
  const auto kicad_ir = kicad_interop::to_symbol_library_ir(parse_library(kicad));
  const auto* kicad_graphics = find_unit(kicad_ir.symbols.front(), "SIM4X32_0_1");
  const auto* kicad_pins = find_unit(kicad_ir.symbols.front(), "SIM4X32_1_1");
  require(kicad_graphics && kicad_graphics->graphics.front().ast.stroke &&
              kicad_graphics->graphics.front().ast.stroke->width &&
              near(*kicad_graphics->graphics.front().ast.stroke->width, 0.0),
          "Expected KiCad output to carry zero stroke width.");
  require(kicad_pins && kicad_pins->pins[0].graphic_style == "inverted",
          "Expected KiCad output to carry inverted pin shape.");
  require(kicad_pins->pins[0].name_effects && kicad_pins->pins[0].name_effects->font &&
              kicad_pins->pins[0].name_effects->font->size &&
              near(kicad_pins->pins[0].name_effects->font->size->x, 1.524),
          "Expected KiCad output to carry unscaled pin font.");
  require(kicad_pins->pins[1].electrical_type == "no_connect",
          "Expected KiCad output to carry no_connect pin type.");

  const auto gsch = kicad_interop::serialize_gsch_symbol_library_from_ir(ir, false);
  require(gsch.find("(italic no)") == std::string::npos, "Expected GSch output to omit default italic=no.");
  require(gsch.find("(face \"Arial\")") == std::string::npos, "Expected GSch output to omit default Arial face.");
  require(gsch.find("(start -12.7 -48.26)") != std::string::npos, "Expected GSch output rectangle start y.");
  require(gsch.find("(end 12.7 48.26)") != std::string::npos, "Expected GSch output rectangle end y.");
  const auto gsch_ir = kicad_interop::to_symbol_library_ir(parse_library(gsch));
  const auto* gsch_graphics = find_unit(gsch_ir.symbols.front(), "SIM4X32_0_1");
  require(gsch_graphics && gsch_graphics->graphics.front().ast.stroke &&
              gsch_graphics->graphics.front().ast.stroke->width &&
              near(*gsch_graphics->graphics.front().ast.stroke->width, 0.0),
          "Expected GSch output to carry zero stroke width.");
  require(gsch_graphics->graphics.front().ast.stroke->visible == false,
          "Expected GSch width 0 reparse to restore visible=false.");

  const auto json_dsym = kicad_interop::serialize_disa_symbol_package_json(symbol, 2, false);
  require(json_dsym.find("IsHomogeneous") == std::string::npos,
          "Expected absent DISA IsHomogeneous to stay absent.");
  require(json_dsym.find("Purpose") == std::string::npos, "Expected absent DISA Purpose to stay absent.");
  require(json_dsym.find("Tolerance") == std::string::npos, "Expected absent DISA Tolerance to stay absent.");
  require(json_dsym.find("Reference") == std::string::npos, "Expected synthesized Reference to stay out of DSYM.");
  require(json_dsym.find("Footprint") == std::string::npos, "Expected synthesized Footprint to stay out of DSYM.");
  require(json_dsym.find("Datasheet") == std::string::npos, "Expected synthesized Datasheet to stay out of DSYM.");
  const auto json_roundtrip =
      kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_json(json_dsym));
  require(kicad_interop::diff_symbol_library_semantics(ir, json_roundtrip).empty(),
          "Expected SIM4X32-style DISA JSON semantics to round-trip.");

  const auto xml_dsym = kicad_interop::serialize_disa_symbol_package_xml(symbol, false);
  require(xml_dsym.find("IsHomogeneous") == std::string::npos,
          "Expected absent XML IsHomogeneous to stay absent.");
  require(xml_dsym.find("Purpose") == std::string::npos, "Expected absent XML Purpose to stay absent.");
  require(xml_dsym.find("Tolerance") == std::string::npos, "Expected absent XML Tolerance to stay absent.");
  require(xml_dsym.find("Reference") == std::string::npos, "Expected synthesized XML Reference to stay out of DSYM.");
  require(xml_dsym.find("Footprint") == std::string::npos, "Expected synthesized XML Footprint to stay out of DSYM.");
  require(xml_dsym.find("Datasheet") == std::string::npos, "Expected synthesized XML Datasheet to stay out of DSYM.");
  const auto xml_roundtrip =
      kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_xml(xml_dsym));
  require(kicad_interop::diff_symbol_library_semantics(ir, xml_roundtrip).empty(),
          "Expected SIM4X32-style DISA XML semantics to round-trip.");
}

void synthesizes_kicad_unit_name_for_non_kicad_subpart_names() {
  const std::string source = R"({
    "Rectangle": [{"ID": "r1", "Position": {"X": 0, "Y": 0}, "Width": 10, "Height": 5, "Rotation": 0}],
    "SymbolShape": [{"ID": "sr", "Shape": "r1", "LineWidth": 0, "LineStyle": "Solid", "FillStyle": "None"}],
    "Symbol": [{"ID": "s1", "Name": "default297x210", "SubPart": [{"Name": "default297x210.1", "Shapes": ["sr"]}]}]
  })";

  const auto package = kicad_interop::parse_disa_symbol_package_json(source);
  require(!kicad_interop::has_blocking_disa_diagnostic(package), "Expected non-KiCad SubPart name to parse.");
  const auto ir = kicad_interop::to_symbol_library_ir(package);
  const auto& symbol = ir.symbols.front();
  require(find_unit(symbol, "default297x210_0_1") != nullptr,
          "Expected non-KiCad SubPart name to use synthesized KiCad unit name.");
  require(find_unit(symbol, "default297x210.1") == nullptr,
          "Expected dotted DISA SubPart name not to be emitted as a KiCad unit name.");

  const auto kicad = kicad_interop::serialize_kicad_symbol_library_from_ir(ir, false);
  require(kicad.find("\"default297x210.1\"") == std::string::npos,
          "Expected KiCad output not to contain dotted unit name.");
  const auto kicad_ir = kicad_interop::to_symbol_library_ir(parse_library(kicad));
  require(find_unit(kicad_ir.symbols.front(), "default297x210_0_1") != nullptr,
          "Expected synthesized unit name to reparse from KiCad output.");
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

void round_trips_disa_to_gsch_supported_semantics() {
  for (const auto& fixture : std::vector<std::pair<const char*, const char*>>{
           {"video_schlib_VCC.json.dsym", "disa-json-dsym"},
           {"video_schlib_VCC.xml.dsym", "disa-xml-dsym"},
       }) {
    const auto source = read_fixture(fixture.first);
    const auto source_ir =
        fixture.second == std::string("disa-json-dsym")
            ? kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_json(source))
            : kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_xml(source));

    const auto exported = kicad_interop::run_symbol_command(
        {
            .command = "convert",
            .input = fixture.first,
            .input_format = fixture.second,
            .formats = {"gsch-symbol-lib"},
            .filename = "video_schlib_VCC",
            .space = 2,
        },
        source);
    require(exported.ok, "Expected DISA fixture to export to GSch.");
    require(exported.artifacts.size() == 1U, "Expected one GSch artifact.");
    const auto gsch_ir = kicad_interop::to_symbol_library_ir(parse_library(exported.artifacts.front().content));
    require(has_pin_text_location(source_ir), "Expected source DISA fixture to contain pin Text2D locations.");
    require(!has_pin_text_location(gsch_ir), "Expected pure GSch reparse not to claim pin Text2D locations.");
    require_gsch_supported_semantics_equal(source_ir, gsch_ir,
                                          "Expected DISA to GSch to preserve GSch-supported semantics.");
  }
}

void round_trips_disa_directory_to_gsch_supported_semantics() {
  const auto json_source = read_fixture("video_schlib_VCC.json.dsym");
  const auto xml_source = read_fixture("video_schlib_VCC.xml.dsym");
  for (const auto& input : std::vector<std::pair<const char*, std::vector<kicad_interop::SymbolCommandBatchFile>>>{
           {"disa-json-dsym", {{"video_schlib_VCC.json.dsym", json_source}}},
           {"disa-xml-dsym", {{"video_schlib_VCC.xml.dsym", xml_source}}},
       }) {
    const auto source_ir =
        input.first == std::string("disa-json-dsym")
            ? kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_json(json_source))
            : kicad_interop::to_symbol_library_ir(kicad_interop::parse_disa_symbol_package_xml(xml_source));
    const auto source_bytes = input.second.front().source.size();
    const auto rebuilt = kicad_interop::run_symbol_command(
        {
            .command = "convert",
            .input = "video_schlib_VCC-dsym-dir",
            .input_format = input.first,
            .formats = {"gsch-symbol-lib"},
            .batch_files = input.second,
            .input_directory_name = "video_schlib_VCC-dsym-dir",
            .source_bytes = source_bytes,
            .space = 2,
        },
        {});
    require(rebuilt.ok, "Expected DISA directory input to rebuild as GSch.");
    require(rebuilt.artifacts.size() == 1U, "Expected one rebuilt GSch artifact.");
    const auto rebuilt_ir = kicad_interop::to_symbol_library_ir(parse_library(rebuilt.artifacts.front().content));
    require(has_pin_text_location(source_ir), "Expected source DISA directory fixture to contain pin Text2D locations.");
    require(!has_pin_text_location(rebuilt_ir), "Expected directory GSch reparse not to claim pin Text2D locations.");
    require_gsch_supported_semantics_equal(source_ir, rebuilt_ir,
                                          "Expected DISA directory to GSch to preserve supported semantics.");
  }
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
TEST(DisaSymbol, PreservesSim4x32DisaDisplaySemantics) {
  preserves_sim4x32_disa_display_semantics();
}
TEST(DisaSymbol, SynthesizesKicadUnitNameForNonKicadSubpartNames) {
  synthesizes_kicad_unit_name_for_non_kicad_subpart_names();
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
TEST(DisaSymbol, RoundTripsDisaToGschSupportedSemantics) {
  round_trips_disa_to_gsch_supported_semantics();
}
TEST(DisaSymbol, RoundTripsDisaDirectoryToGschSupportedSemantics) {
  round_trips_disa_directory_to_gsch_supported_semantics();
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
      preserves_sim4x32_disa_display_semantics, synthesizes_kicad_unit_name_for_non_kicad_subpart_names,
      escapes_control_characters_for_gsch_and_blocks_kicad_export, blocks_empty_disa_export,
      routes_cli_disa_convert_to_symbol_ir_json, round_trips_disa_to_gsch_supported_semantics,
      round_trips_disa_directory_to_gsch_supported_semantics,
      round_trips_kicad_through_disa_json_and_xml_losslessly, cross_round_trips_disa_json_and_xml_with_lossless_source,
      round_trips_multi_symbol_gsch_through_xml_dsym_directory_losslessly,
      round_trips_multi_symbol_kicad_through_disa_directories_without_metadata_noise,
      blocks_tampered_lossless_json_summary, blocks_tampered_lossless_property_summary);
}
#endif
