#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/footprint.hpp"
#include "kicad_interop/sexpr.hpp"

#include <optional>
#include <stdexcept>
#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

bool has_diagnostic_code(const kicad_interop::DisaFootprintPackage& package, const std::string& code) {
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

bool contains(const std::vector<std::string>& values, const std::string& expected) {
  for (const auto& value : values) {
    if (value == expected) return true;
  }
  return false;
}

std::string node_head(const kicad_interop::SExprNode& node) {
  if (!node.is_list() || node.items.empty() || !node.items.front().is_atom()) return "";
  return node.items.front().value;
}

std::optional<std::string> property_value(const std::string& sexpr, const std::string& key) {
  const auto document = kicad_interop::parse_s_expr_document(sexpr);
  if (document.expressions.empty() || !document.expressions.front().is_list()) return std::nullopt;
  for (const auto& item : document.expressions.front().items) {
    if (node_head(item) != "property" || item.items.size() < 3U || !item.items[1].is_atom() ||
        !item.items[2].is_atom()) {
      continue;
    }
    if (item.items[1].value == key) return item.items[2].value;
  }
  return std::nullopt;
}

const kicad_interop::SExprNode* child_list(const kicad_interop::SExprNode& node, const std::string& head) {
  if (!node.is_list()) return nullptr;
  for (const auto& item : node.items) {
    if (node_head(item) == head) return &item;
  }
  return nullptr;
}

const kicad_interop::SExprNode* first_top_level_list(const kicad_interop::SExprNode& root,
                                                     const std::string& head) {
  if (!root.is_list()) return nullptr;
  for (const auto& item : root.items) {
    if (node_head(item) == head) return &item;
  }
  return nullptr;
}

const kicad_interop::SExprNode* top_level_list_with_atom(const kicad_interop::SExprNode& root,
                                                         const std::string& head, std::size_t atom_index,
                                                         const std::string& value) {
  if (!root.is_list()) return nullptr;
  for (const auto& item : root.items) {
    if (node_head(item) == head && item.items.size() > atom_index && item.items[atom_index].is_atom() &&
        item.items[atom_index].value == value) {
      return &item;
    }
  }
  return nullptr;
}

bool has_direct_atom(const kicad_interop::SExprNode& node, const std::string& value) {
  if (!node.is_list()) return false;
  for (const auto& item : node.items) {
    if (item.is_atom() && item.value == value) return true;
  }
  return false;
}

double number_at(const kicad_interop::SExprNode& node, std::size_t index) {
  if (!node.is_list() || node.items.size() <= index || !node.items[index].is_atom()) {
    throw std::runtime_error("Expected numeric atom.");
  }
  return std::stod(node.items[index].value);
}

void require_near(double actual, double expected, const std::string& message) {
  require(actual > expected - 0.0001 && actual < expected + 0.0001, message);
}

void parses_dfoo_json_and_xml_into_footprint_ir() {
  const auto json = kicad_interop::parse_disa_footprint_package_json(read_fixture("BUSPCI.json.dfoo"));
  require(!kicad_interop::has_blocking_footprint_diagnostic(json), "Expected valid BUSPCI JSON DFOO.");
  require(json.ir.footprints.size() == 1U, "Expected one JSON footprint.");
  require(json.ir.footprints.front().name == "BUSPCI", "Expected BUSPCI footprint name.");
  require(json.ir.footprints.front().pads.size() == 120U, "Expected 120 JSON pads.");
  require(json.ir.footprints.front().lines.size() == 7U, "Expected 7 JSON footprint lines.");
  require(json.ir.footprints.front().attributes.size() == 3U, "Expected 3 JSON footprint attributes.");

  const auto xml = kicad_interop::parse_disa_footprint_package_xml(read_fixture("BUSPCI.xml.dfoo"));
  require(!kicad_interop::has_blocking_footprint_diagnostic(xml), "Expected valid BUSPCI XML DFOO.");
  require(xml.ir.footprints.size() == 1U, "Expected one XML footprint.");
  require(xml.ir.footprints.front().pads.size() == 120U, "Expected 120 XML pads.");
  require(xml.ir.footprints.front().lines.size() == 7U, "Expected 7 XML footprint lines.");
  require(xml.ir.footprints.front().attributes.size() == 3U, "Expected 3 XML footprint attributes.");
}

void parses_extended_dfoo_geometry_subset() {
  const std::string dfoo = R"json({
    "Circle2D": [
      {"ID": "pad-circle", "CenterPoint": {"X": 0.1, "Y": -0.2}, "Radius": 0.6},
      {"ID": "drill-circle", "CenterPoint": {"X": 0, "Y": 0}, "Radius": 0.3},
      {"ID": "line-circle", "CenterPoint": {"X": 0, "Y": 0}, "Radius": 1.2}
    ],
    "Arc2D": [
      {"ID": "arc1", "CenterPoint": {"X": 0, "Y": 0}, "Radius": 2.0, "StartAngle": 0, "EndAngle": 1.5707963267948966}
    ],
    "LineSegment2D": [
      {"ID": "seg1", "StartPoint": {"X": -1, "Y": -1}, "EndPoint": {"X": 1, "Y": -1}},
      {"ID": "seg2", "StartPoint": {"X": -1, "Y": 1}, "EndPoint": {"X": 1, "Y": 1}}
    ],
    "Polycurve2D": [
      {"ID": "curve1", "Curve": ["seg1", "arc1"]},
      {"ID": "outline1", "Curve": ["seg1", "seg2"]}
    ],
    "Polygon2D": [
      {"ID": "polygon1", "Outline": "outline1", "Hole": []}
    ],
    "FootprintLine": [
      {"ID": "line1", "Layer": "DocumentLayer", "LineWidth": 0.12, "Shape": "curve1"},
      {"ID": "line2", "Layer": "TopSilkscreenLayer", "LineWidth": 0.1, "Shape": "line-circle"}
    ],
    "FootprintRegion": [
      {"ID": "region1", "Layer": "DocumentLayer", "RegionType": "Copper", "Shape": "polygon1"}
    ],
    "Text2D": [
      {"ID": "text1", "Text": "REF**", "OriginPoint": {"X": 0, "Y": 0}, "Rotation": 0, "FontSize": 1.0}
    ],
    "FootprintAttribute": [
      {"ID": "attr1", "Layer": "TopSilkscreenLayer", "Key": "Designator", "Text": "text1", "Value": "REF**", "ValueVisible": true}
    ],
    "PadShape": [
      {"ID": "pad-shape1", "Shape": ["pad-circle"]}
    ],
    "PadStack": [
      {"ID": "stack1",
       "LayerPadShape": [
         {"Layer": "TopLayer", "RegularPad": "pad-shape1"},
         {"Layer": "BottomLayer", "RegularPad": "pad-shape1"},
         {"Layer": "InnerLayer", "RegularPad": "pad-shape1"},
         {"Layer": "TopSolderMaskLayer", "RegularPad": "pad-shape1"},
         {"Layer": "BottomSolderMaskLayer", "RegularPad": "pad-shape1"},
         {"Layer": "TopPasteMaskLayer", "RegularPad": "pad-shape1"}
       ],
       "Drill": {"HoleShape": "drill-circle", "Plated": true}}
    ],
    "Pad": [
      {"ID": "pad1", "Location": {"X": 1, "Y": 2}, "PadNumber": "1", "PadStack": "stack1", "Rotation": 0}
    ],
    "Footprint": [
      {"ID": "fp1", "Name": "extended", "Pad": ["pad1"], "Shapes": ["line1", "line2", "region1", "attr1"]}
    ]
  })json";

  const auto package = kicad_interop::parse_disa_footprint_package_json(dfoo);
  require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected extended DFOO subset to parse.");
  const auto& footprint = package.ir.footprints.front();
  require(footprint.pads.size() == 1U, "Expected one extended pad.");
  const auto& pad = footprint.pads.front();
  require(pad.type == "thru_hole", "Expected plated drill to become KiCad thru_hole.");
  require(pad.shape == "circle", "Expected Circle2D pad shape.");
  require(pad.drill_diameter && *pad.drill_diameter > 0.59 && *pad.drill_diameter < 0.61,
          "Expected drill diameter from Circle2D hole shape.");
  require(contains(pad.layers, "*.Cu"), "Expected InnerLayer/thru-hole copper layer set.");
  require(!contains(pad.layers, "F.Paste"), "Expected thru-hole pads to omit paste layers.");
  require(footprint.lines.size() > 6U, "Expected arc, circle and region outlines to project to line segments.");

  const kicad_interop::KicadFootprintAst ast{.root_token = "disa-json-dfoo", .format_id = "disa-json-dfoo"};
  const auto exported = kicad_interop::export_footprint_artifacts(
      ast, package.ir, {.formats = {"kicad-footprint", "footprint-ir-json"}, .filename = "extended"});
  require(exported.ok, "Expected extended DFOO KiCad export.");
  std::string native;
  for (const auto& artifact : exported.artifacts) {
    if (artifact.format_id == "kicad-footprint") native = artifact.content;
  }
  require(!native.empty(), "Expected KiCad footprint artifact.");
  require(native.find("thru_hole") != std::string::npos, "Expected KiCad thru_hole pad.");
  require(native.find("circle") != std::string::npos, "Expected KiCad circle pad.");
  require(native.find("drill") != std::string::npos, "Expected KiCad drill field.");
  require(native.find("Dwgs.User") != std::string::npos, "Expected DocumentLayer to map to Dwgs.User.");
  const auto reparsed = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(native));
  require(reparsed.ir.footprints.front().pads.front().type == "thru_hole", "Expected KiCad reparse to keep pad type.");
  require(reparsed.ir.footprints.front().pads.front().drill_diameter.has_value(), "Expected KiCad reparse to keep drill.");
}

void exports_dfoo_to_kicad_mod_and_reparses() {
  const auto package = kicad_interop::parse_disa_footprint_package_json(read_fixture("BUSPCI.json.dfoo"));
  require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected valid DFOO input.");
  const kicad_interop::KicadFootprintAst ast{.root_token = "disa-json-dfoo", .format_id = "disa-json-dfoo"};
  const auto exported = kicad_interop::export_footprint_artifacts(
      ast, package.ir, {.formats = {"kicad-footprint", "footprint-ir-json"}, .filename = "BUSPCI"});
  require(exported.ok, "Expected footprint export success.");
  require(exported.artifacts.size() == 2U, "Expected native and IR artifacts.");
  const auto reparsed =
      kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(exported.artifacts.front().content));
  const auto& footprint = reparsed.ir.footprints.front();
  require(footprint.name == "BUSPCI", "Expected KiCad footprint name.");
  require(footprint.pads.size() == 120U, "Expected KiCad pads.");
  require(footprint.pads.front().number == "A1", "Expected first A-side pad.");
  require(footprint.pads.front().layers.front() == "B.Cu", "Expected first pad on bottom copper.");
  require(footprint.pads[60].number == "B1", "Expected first B-side pad.");
  require(footprint.pads[60].layers.front() == "F.Cu", "Expected B-side pad on top copper.");
  require(footprint.lines.size() == 7U, "Expected KiCad footprint lines.");
}

void exports_dfoo_to_gftp_s_expression() {
  const auto assert_gftp = [](const std::string& source, const std::string& format_id,
                              const kicad_interop::DisaFootprintPackage& package) {
    require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected valid DFOO input.");
    const kicad_interop::KicadFootprintAst ast{.root_token = package.format_id, .format_id = package.format_id};
    const auto exported = kicad_interop::export_footprint_artifacts(
        ast, package.ir, {.formats = {"gftp-footprint"},
                          .filename = "BUSPCI",
                          .lossless_source = kicad_interop::make_footprint_lossless_source(format_id, source)});
    require(exported.ok, "Expected GFTP export success.");
    require(exported.artifacts.size() == 1U, "Expected one GFTP artifact.");
    const auto& artifact = exported.artifacts.front();
    require(artifact.filename == "BUSPCI.gftp", "Expected GFTP filename.");
    require(artifact.format_id == "gftp-footprint", "Expected GFTP format id.");
    require(artifact.content.find("(footprint") != std::string::npos, "Expected GFTP footprint root.");
    require(artifact.content.find("\"BUSPCI\"") != std::string::npos, "Expected GFTP footprint name.");
    require(artifact.content.find("(generator gpcbeditor)") != std::string::npos, "Expected GFTP generator.");
    require(artifact.content.find("(layer \"TOP\")") != std::string::npos, "Expected GFTP root layer.");
    require(artifact.content.find("(descr \"BUSPCI\")") != std::string::npos, "Expected GFTP description.");
    require(artifact.content.find("(desc ") == std::string::npos, "Expected GFTP to avoid legacy desc node.");
    require(artifact.content.find("(fp_text") != std::string::npos, "Expected GFTP text nodes.");
    require(artifact.content.find("reference") != std::string::npos, "Expected GFTP reference text.");
    require(artifact.content.find("value") != std::string::npos, "Expected GFTP value text.");
    require(artifact.content.find("user") != std::string::npos, "Expected GFTP user text nodes.");
    require(artifact.content.find("(font") != std::string::npos, "Expected GFTP font node.");
    require(artifact.content.find("thickness") != std::string::npos, "Expected GFTP font thickness.");
    require(artifact.content.find("(property") != std::string::npos, "Expected GFTP property nodes.");
    require(artifact.content.find("\"Name\"") != std::string::npos, "Expected GFTP Name property.");
    require(artifact.content.find("\"Device\"") != std::string::npos, "Expected GFTP Device property.");
    require(artifact.content.find("(fp_line") != std::string::npos, "Expected GFTP line nodes.");
    require(artifact.content.find("(layer \"SILKTOP\")") != std::string::npos, "Expected GFTP silkscreen line layer.");
    require(artifact.content.find("(subclass 0 197)") != std::string::npos, "Expected GFTP line subclass.");
    require(artifact.content.find("(subclass_des \"Board Geometry\" \"Silkscreen_Top\")") != std::string::npos,
            "Expected GFTP line subclass description.");
    require(artifact.content.find("(pad") != std::string::npos, "Expected GFTP pad nodes.");
    require(property_value(artifact.content, "KicadInteropLossless.SchemaVersion") == std::optional<std::string>("1.0"),
            "Expected GFTP lossless schema version property.");
    require(property_value(artifact.content, "KicadInteropLossless.FormatId") == std::optional<std::string>(format_id),
            "Expected GFTP lossless format id property.");
    require(property_value(artifact.content, "KicadInteropLossless.Content") == std::optional<std::string>(source),
            "Expected GFTP lossless content property to restore DFOO source exactly.");
    const auto document = kicad_interop::parse_s_expr_document(artifact.content);
    require(document.expressions.size() == 1U, "Expected GFTP to remain valid S-expression.");
    const auto& root = document.expressions.front();
    require(node_head(root) == "footprint", "Expected GFTP footprint root after parsing.");

    const auto* reference = top_level_list_with_atom(root, "fp_text", 1, "reference");
    require(reference != nullptr, "Expected GFTP reference text node.");
    const auto* reference_at = child_list(*reference, "at");
    require(reference_at != nullptr, "Expected GFTP reference text at node.");
    require_near(number_at(*reference_at, 1), -35.941, "Expected GFTP reference text X to stay unchanged.");
    require_near(number_at(*reference_at, 2), -4.699, "Expected GFTP reference text Y to be flipped.");
    const auto* reference_tstamp = child_list(*reference, "tstamp");
    require(reference_tstamp && reference_tstamp->items.size() > 1U && reference_tstamp->items[1].value == "g152",
            "Expected GFTP reference text tstamp from source ID.");

    const auto* effects = child_list(*reference, "effects");
    const auto* font = effects ? child_list(*effects, "font") : nullptr;
    require(font != nullptr, "Expected GFTP reference text font node.");
    require(child_list(*font, "size") != nullptr, "Expected GFTP font size node.");
    require(child_list(*font, "thickness") != nullptr, "Expected GFTP font thickness node.");
    require(!has_direct_atom(*font, "A"), "Expected GFTP font node to omit legacy A atom.");

    const auto* line = first_top_level_list(root, "fp_line");
    require(line != nullptr, "Expected GFTP line node.");
    const auto* start = child_list(*line, "start");
    const auto* end = child_list(*line, "end");
    require(start != nullptr && end != nullptr, "Expected GFTP line start/end nodes.");
    require_near(number_at(*start, 2), -3.81, "Expected GFTP line start Y to be flipped.");
    require_near(number_at(*end, 2), 4.445, "Expected GFTP line end Y to be flipped.");
    const auto* line_tstamp = child_list(*line, "tstamp");
    require(line_tstamp && line_tstamp->items.size() > 1U && line_tstamp->items[1].value == "g3",
            "Expected GFTP line tstamp from source ID.");

    const auto* pad = first_top_level_list(root, "pad");
    require(pad != nullptr, "Expected GFTP pad node.");
    require(pad->items.size() > 2U && pad->items[2].is_atom() && pad->items[2].value == "rect",
            "Expected GFTP pad to use shape as the second token.");
    require(!has_direct_atom(*pad, "smd"), "Expected GFTP pad node to omit KiCad pad type token.");
    const auto* pad_at = child_list(*pad, "at");
    require(pad_at != nullptr, "Expected GFTP pad at node.");
    require_near(number_at(*pad_at, 1), -62.357, "Expected GFTP first pad X to stay unchanged.");
    require_near(number_at(*pad_at, 2), 2.746, "Expected GFTP first pad Y to be flipped.");
    const auto* pad_tstamp = child_list(*pad, "tstamp");
    require(pad_tstamp && pad_tstamp->items.size() > 1U && pad_tstamp->items[1].value == "g25",
            "Expected GFTP pad tstamp from source ID.");
  };

  const auto json_source = read_fixture("BUSPCI.json.dfoo");
  assert_gftp(json_source, "disa-json-dfoo", kicad_interop::parse_disa_footprint_package_json(json_source));
  const auto xml_source = read_fixture("BUSPCI.xml.dfoo");
  assert_gftp(xml_source, "disa-xml-dfoo", kicad_interop::parse_disa_footprint_package_xml(xml_source));
}

void parses_rohs_gftp_reference_layers() {
  const auto rohs = read_fixture("ROHS.gftp");
  const auto document = kicad_interop::parse_s_expr_document(rohs);
  require(document.expressions.size() == 1U, "Expected ROHS GFTP single root.");
  const auto ast = kicad_interop::parse_kicad_footprint(document);
  require(!ast.ir.footprints.empty(), "Expected ROHS GFTP footprint IR.");
  require(!ast.ir.footprints.front().lines.empty(), "Expected ROHS GFTP line geometry.");
  require(ast.ir.footprints.front().lines.front().layer == "F.SilkS",
          "Expected GFTP SILKTOP line layer to canonicalize to F.SilkS.");
}

void round_trips_kicad_mod_through_dfoo_json_and_xml() {
  const auto package = kicad_interop::parse_disa_footprint_package_json(read_fixture("BUSPCI.json.dfoo"));
  const kicad_interop::KicadFootprintAst source_ast{.root_token = "disa-json-dfoo", .format_id = "disa-json-dfoo"};
  const auto native = kicad_interop::export_footprint_artifacts(source_ast, package.ir,
                                                                {.formats = {"kicad-footprint"}, .filename = "BUSPCI"});
  require(native.ok, "Expected DFOO to KiCad success.");
  const auto kicad_source = native.artifacts.front().content;

  const auto dfoo = kicad_interop::run_footprint_command(
      {
          .command = "convert",
          .input = "BUSPCI.kicad_mod",
          .formats = {"disa-json-dfoo", "disa-xml-dfoo"},
          .filename = "BUSPCI",
          .space = 2,
      },
      kicad_source);
  require(dfoo.ok, "Expected KiCad to DFOO success.");

  for (const auto& format : {"disa-json-dfoo", "disa-xml-dfoo"}) {
    const auto back = kicad_interop::run_footprint_command(
        {
            .command = "convert",
            .input = std::string("BUSPCI.") + (std::string(format) == "disa-json-dfoo" ? "json.dfoo" : "xml.dfoo"),
            .input_format = format,
            .formats = {"kicad-footprint"},
            .filename = "BUSPCI-back",
            .space = 2,
        },
        artifact_with_format(dfoo, format).content);
    require(back.ok, "Expected DFOO back to KiCad success.");
    const auto before = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(kicad_source)).ir;
    const auto after =
        kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(back.artifacts.front().content)).ir;
    require(kicad_interop::diff_footprint_semantics(before, after).empty(),
            "Expected KiCad footprint semantics to round-trip through DFOO.");
  }
}

void documents_dfoo_to_kicad_attribute_projection_boundary() {
  const auto package = kicad_interop::parse_disa_footprint_package_json(read_fixture("BUSPCI.json.dfoo"));
  require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected valid DFOO input.");
  const kicad_interop::KicadFootprintAst ast{.root_token = "disa-json-dfoo", .format_id = "disa-json-dfoo"};
  const auto exported = kicad_interop::export_footprint_artifacts(
      ast, package.ir, {.formats = {"kicad-footprint"}, .filename = "BUSPCI"});
  require(exported.ok, "Expected DFOO to KiCad footprint export success.");

  const auto reparsed =
      kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(exported.artifacts.front().content));
  const auto changes = kicad_interop::diff_footprint_semantics(package.ir, reparsed.ir);
  require(!changes.empty(), "Expected DFOO text attribute projection boundary to be explicit.");
  require(changes.front().path == "footprints[0].attributes.count", "Expected attribute count boundary.");
}

void reports_blocking_dfoo_diagnostics() {
  std::string unsupported_layer = read_fixture("BUSPCI.json.dfoo");
  const auto position = unsupported_layer.find("TopSilkscreenLayer");
  require(position != std::string::npos, "Expected layer fixture text.");
  unsupported_layer.replace(position, std::string("TopSilkscreenLayer").size(), "InnerLayer");
  const auto bad_layer = kicad_interop::parse_disa_footprint_package_json(unsupported_layer);
  require(has_diagnostic_code(bad_layer, "UNSUPPORTED_DFOO_LAYER"), "Expected unsupported layer diagnostic.");

  const auto unsafe_xml = kicad_interop::parse_disa_footprint_package_xml(
      "<?xml version=\"1.0\"?><!DOCTYPE root><root "
      "xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"/>");
  require(has_diagnostic_code(unsafe_xml, "XML_UNSAFE_CONSTRUCT"), "Expected unsafe XML diagnostic.");

  const auto unterminated_comment = kicad_interop::parse_disa_footprint_package_json(
      "{\"Footprint\":[{\"ID\":\"fp1\",\"Name\":\"F\"}]} /* bad");
  require(has_diagnostic_code(unterminated_comment, "INVALID_JSON"),
          "Expected unterminated JSON block comment diagnostic.");
}

void routes_cli_footprint_convert_and_blocks_cross_kind() {
  const auto source = read_fixture("BUSPCI.json.dfoo");
  const auto result = kicad_interop::run_footprint_command(
      {
          .command = "convert",
          .input = "BUSPCI.json.dfoo",
          .input_format = "disa-json-dfoo",
          .formats = {"kicad-footprint", "footprint-ir-json"},
          .filename = "BUSPCI",
          .space = 2,
      },
      source);
  require(result.ok, "Expected footprint command success.");
  require(result.metrics.footprint_count == 1U, "Expected footprint count metric.");
  require(result.metrics.footprint_pad_count == 120U, "Expected footprint pad count metric.");
  require(result.metrics.footprint_graphic_count == 10U, "Expected footprint graphic count metric.");

  const auto symbol_source = read_fixture("tlp250.kicad_sym");
  const auto blocked = kicad_interop::run_symbol_command(
      {
          .command = "convert",
          .input = "tlp250.kicad_sym",
          .formats = {"kicad-footprint"},
          .filename = "tlp250",
      },
      symbol_source);
  require(!blocked.ok, "Expected symbol to footprint export to be blocked.");
  require(has_result_diagnostic_code(blocked, "UNSUPPORTED_EXPORT"), "Expected unsupported symbol export diagnostic.");
  require(blocked.artifacts.empty(), "Expected blocked cross-kind route to produce no artifacts.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(Footprint, ParsesDfooJsonAndXmlIntoFootprintIr) {
  parses_dfoo_json_and_xml_into_footprint_ir();
}
TEST(Footprint, ParsesExtendedDfooGeometrySubset) {
  parses_extended_dfoo_geometry_subset();
}
TEST(Footprint, ExportsDfooToKicadModAndReparses) {
  exports_dfoo_to_kicad_mod_and_reparses();
}
TEST(Footprint, ExportsDfooToGftpSExpression) {
  exports_dfoo_to_gftp_s_expression();
}
TEST(Footprint, ParsesRohsGftpReferenceLayers) {
  parses_rohs_gftp_reference_layers();
}
TEST(Footprint, RoundTripsKicadModThroughDfooJsonAndXml) {
  round_trips_kicad_mod_through_dfoo_json_and_xml();
}
TEST(Footprint, DocumentsDfooToKicadAttributeProjectionBoundary) {
  documents_dfoo_to_kicad_attribute_projection_boundary();
}
TEST(Footprint, ReportsBlockingDfooDiagnostics) {
  reports_blocking_dfoo_diagnostics();
}
TEST(Footprint, RoutesCliFootprintConvertAndBlocksCrossKind) {
  routes_cli_footprint_convert_and_blocks_cross_kind();
}
#else
int main() {
  return kicad_interop::test::run_fallback(
      parses_dfoo_json_and_xml_into_footprint_ir, parses_extended_dfoo_geometry_subset,
      exports_dfoo_to_kicad_mod_and_reparses,
      exports_dfoo_to_gftp_s_expression, parses_rohs_gftp_reference_layers,
      round_trips_kicad_mod_through_dfoo_json_and_xml, documents_dfoo_to_kicad_attribute_projection_boundary,
      reports_blocking_dfoo_diagnostics, routes_cli_footprint_convert_and_blocks_cross_kind);
}
#endif
