#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/footprint.hpp"
#include "kicad_interop/sexpr.hpp"

#include <cctype>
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

bool has_export_diagnostic_code(const kicad_interop::FootprintExportResult& result, const std::string& code) {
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

const kicad_interop::SExprNode* child_list_with_child_atom(const kicad_interop::SExprNode& node,
                                                           const std::string& head,
                                                           const std::string& child_head,
                                                           const std::string& value) {
  if (!node.is_list()) return nullptr;
  for (const auto& item : node.items) {
    if (node_head(item) != head) continue;
    const auto* child = child_list(item, child_head);
    if (child && child->items.size() > 1U && child->items[1].is_atom() && child->items[1].value == value) {
      return &item;
    }
  }
  return nullptr;
}

const kicad_interop::SExprNode* top_level_list_with_child_atom(const kicad_interop::SExprNode& root,
                                                               const std::string& head,
                                                               const std::string& child_head,
                                                               const std::string& value) {
  return child_list_with_child_atom(root, head, child_head, value);
}

bool has_direct_atom(const kicad_interop::SExprNode& node, const std::string& value) {
  if (!node.is_list()) return false;
  for (const auto& item : node.items) {
    if (item.is_atom() && item.value == value) return true;
  }
  return false;
}

bool is_uuid_format(const std::string& value) {
  if (value.size() != 36U) return false;
  for (std::size_t index = 0; index < value.size(); ++index) {
    const bool dash = index == 8U || index == 13U || index == 18U || index == 23U;
    if (dash) {
      if (value[index] != '-') return false;
    } else if (!std::isxdigit(static_cast<unsigned char>(value[index]))) {
      return false;
    }
  }
  return true;
}

std::string tstamp_value(const kicad_interop::SExprNode& node) {
  const auto* tstamp = child_list(node, "tstamp");
  if (!tstamp || tstamp->items.size() <= 1U || !tstamp->items[1].is_atom()) return "";
  return tstamp->items[1].value;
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
  require(json.ir.footprints.front().pad_stacks.size() == 2U, "Expected 2 JSON pad stacks.");
  require(json.ir.footprints.front().pad_stacks.front().name == "g24", "Expected JSON pad stack name fallback.");
  require(json.ir.footprints.front().pad_stacks.front().type == "BlindBuriedVia", "Expected JSON pad stack type.");
  require(json.ir.footprints.front().pads.front().pad_stack == "g24", "Expected first JSON pad stack reference.");
  require(json.ir.footprints.front().lines.size() == 7U, "Expected 7 JSON footprint lines.");
  require(json.ir.footprints.front().attributes.size() == 3U, "Expected 3 JSON footprint attributes.");

  const auto xml = kicad_interop::parse_disa_footprint_package_xml(read_fixture("BUSPCI.xml.dfoo"));
  require(!kicad_interop::has_blocking_footprint_diagnostic(xml), "Expected valid BUSPCI XML DFOO.");
  require(xml.ir.footprints.size() == 1U, "Expected one XML footprint.");
  require(xml.ir.footprints.front().pads.size() == 120U, "Expected 120 XML pads.");
  require(xml.ir.footprints.front().pad_stacks.size() == 2U, "Expected 2 XML pad stacks.");
  require(xml.ir.footprints.front().pad_stacks.front().name == "g24", "Expected XML pad stack name fallback.");
  require(xml.ir.footprints.front().pad_stacks.front().type == "BlindBuriedVia", "Expected XML pad stack type.");
  require(xml.ir.footprints.front().pads.front().pad_stack == "g24", "Expected first XML pad stack reference.");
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
  require(footprint.pad_stacks.size() == 1U, "Expected one extended pad stack.");
  const auto& pad = footprint.pads.front();
  require(pad.pad_stack == "stack1", "Expected extended pad to reference PadStack name.");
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
    require(artifact.content.find("(gpadstack") != std::string::npos, "Expected GFTP pad stack nodes.");
    require(artifact.content.find("(padstack_name") != std::string::npos, "Expected GFTP pad stack references.");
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
    const auto* bottom_stack = top_level_list_with_child_atom(root, "gpadstack", "name", "g24");
    require(bottom_stack != nullptr, "Expected GFTP gpadstack from DFOO PadStack ID.");
    const auto* bottom_design = child_list(*bottom_stack, "design_layer");
    const auto* bottom_solder = child_list_with_child_atom(*bottom_stack, "mask_layer", "type", "mask_solder_bottom");
    const auto* bottom_paste = child_list_with_child_atom(*bottom_stack, "mask_layer", "type", "mask_past_bottom");
    require(bottom_design && bottom_solder && bottom_paste,
            "Expected bottom GFTP stack to carry native design, solder and paste layers.");
    require(child_list(*bottom_design, "mappedname")->items[1].value == "BOTTOM",
            "Expected g24 design layer to map to BOTTOM.");
    const auto* top_stack = top_level_list_with_child_atom(root, "gpadstack", "name", "g85");
    require(top_stack != nullptr, "Expected top GFTP gpadstack from DFOO PadStack ID.");
    const auto* top_design = child_list(*top_stack, "design_layer");
    require(top_design && child_list(*top_design, "mappedname")->items[1].value == "TOP",
            "Expected g85 design layer to map to TOP.");
    require(child_list_with_child_atom(*top_stack, "mask_layer", "type", "mask_solder_top") != nullptr &&
                child_list_with_child_atom(*top_stack, "mask_layer", "type", "mask_past_top") != nullptr,
            "Expected top GFTP stack to carry native solder and paste layers.");
    require(child_list(*bottom_stack, "size") == nullptr && child_list(*bottom_stack, "layers") == nullptr,
            "Expected native GFTP stack to avoid legacy direct size/layers.");
    const auto* bottom_regular = child_list(*bottom_design, "regularpad");
    const auto* bottom_rectangle = bottom_regular ? child_list(*bottom_regular, "rectangle") : nullptr;
    require(bottom_rectangle != nullptr, "Expected BUSPCI native rectangle geometry.");
    require(number_at(*child_list(*bottom_rectangle, "width"), 1) == 1016000,
            "Expected GFTP width to use rounded integer units.");
    require(number_at(*child_list(*bottom_rectangle, "height"), 1) == 6000000,
            "Expected GFTP height to use rounded integer units.");
    require(number_at(*child_list(*bottom_rectangle, "offsetX"), 1) == 508000,
            "Expected GFTP offset X to use rounded integer units.");
    require(number_at(*child_list(*bottom_rectangle, "offsetY"), 1) == 3000000,
            "Expected GFTP offset Y to use rounded, flipped integer units.");

    const auto* reference = top_level_list_with_atom(root, "fp_text", 1, "reference");
    require(reference != nullptr, "Expected GFTP reference text node.");
    const auto* reference_at = child_list(*reference, "at");
    require(reference_at != nullptr, "Expected GFTP reference text at node.");
    require_near(number_at(*reference_at, 1), -35.941, "Expected GFTP reference text X to stay unchanged.");
    require_near(number_at(*reference_at, 2), -4.699, "Expected GFTP reference text Y to be flipped.");
    const auto reference_stamp = tstamp_value(*reference);
    require(is_uuid_format(reference_stamp), "Expected GFTP reference text tstamp to be UUID format.");
    require(reference_stamp != "g152", "Expected GFTP reference text tstamp to avoid source ID fallback.");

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
    const auto line_stamp = tstamp_value(*line);
    require(is_uuid_format(line_stamp), "Expected GFTP line tstamp to be UUID format.");
    require(line_stamp != "g3", "Expected GFTP line tstamp to avoid source ID fallback.");

    const auto* pad = first_top_level_list(root, "pad");
    require(pad != nullptr, "Expected GFTP pad node.");
    require(!has_direct_atom(*pad, "rect"), "Expected GFTP pad node to omit shape token.");
    require(!has_direct_atom(*pad, "smd"), "Expected GFTP pad node to omit KiCad pad type token.");
    const auto* pad_at = child_list(*pad, "at");
    require(pad_at != nullptr, "Expected GFTP pad at node.");
    require_near(number_at(*pad_at, 1), -62.865, "Expected GFTP pad X to exclude the stack offset once.");
    require_near(number_at(*pad_at, 2), -0.254, "Expected GFTP pad Y to exclude the stack offset once, then flip.");
    const auto* pad_stack_name = child_list(*pad, "padstack_name");
    require(pad_stack_name && pad_stack_name->items.size() > 1U && pad_stack_name->items[1].value == "g24",
            "Expected GFTP pad to reference matching gpadstack name.");
    require(child_list(*pad, "size") == nullptr, "Expected GFTP pad node to omit inline size.");
    require(child_list(*pad, "layers") == nullptr, "Expected GFTP pad node to omit inline layers.");
    const auto pad_stamp = tstamp_value(*pad);
    require(is_uuid_format(pad_stamp), "Expected GFTP pad tstamp to be UUID format.");
    require(pad_stamp != "g25", "Expected GFTP pad tstamp to avoid source ID fallback.");
  };

  const auto json_source = read_fixture("BUSPCI.json.dfoo");
  assert_gftp(json_source, "disa-json-dfoo", kicad_interop::parse_disa_footprint_package_json(json_source));
  const auto xml_source = read_fixture("BUSPCI.xml.dfoo");
  assert_gftp(xml_source, "disa-xml-dfoo", kicad_interop::parse_disa_footprint_package_xml(xml_source));
}

std::string export_gftp_from_json_source(const std::string& source) {
  const auto package = kicad_interop::parse_disa_footprint_package_json(source);
  require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected minimal DFOO input.");
  const kicad_interop::KicadFootprintAst ast{.root_token = package.format_id, .format_id = package.format_id};
  const auto exported = kicad_interop::export_footprint_artifacts(
      ast, package.ir, {.formats = {"gftp-footprint"}, .filename = "minimal"});
  require(exported.ok, "Expected minimal DFOO GFTP export.");
  require(exported.artifacts.size() == 1U, "Expected one minimal GFTP artifact.");
  return exported.artifacts.front().content;
}

void exports_multilayer_through_pin_with_consistent_offsets() {
  const std::string source = R"json({
    "Rectangle": [
      {"ID": "top-rect", "Position": {"X": 0.1, "Y": -0.2}, "Rotation": 0, "Width": 1, "Height": 2},
      {"ID": "bottom-rect", "Position": {"X": 0.3, "Y": -0.4}, "Rotation": 0, "Width": 1.2, "Height": 2.2}
    ],
    "Circle2D": [{"ID": "hole", "CenterPoint": {"X": 0, "Y": 0}, "Radius": 0.5}],
    "PadShape": [
      {"ID": "top-shape", "Shape": ["top-rect"]},
      {"ID": "bottom-shape", "Shape": ["bottom-rect"]}
    ],
    "PadStack": [{
      "ID": "through-stack",
      "LayerPadShape": [
        {"Layer": "TopLayer", "RegularPad": "top-shape"},
        {"Layer": "BottomLayer", "RegularPad": "bottom-shape"}
      ],
      "Drill": {"HoleShape": "hole", "Plated": true}
    }],
    "Pad": [{
      "ID": "pad1", "Location": {"X": 2, "Y": 3}, "PadNumber": "1",
      "PadStack": "through-stack", "Rotation": 0
    }],
    "Footprint": [{"ID": "fp1", "Name": "through", "Pad": ["pad1"], "Shapes": []}]
  })json";

  const auto package = kicad_interop::parse_disa_footprint_package_json(source);
  require(!kicad_interop::has_blocking_footprint_diagnostic(package), "Expected supported plated DFOO drill.");
  const auto& source_pad = package.ir.footprints.front().pads.front();
  require_near(source_pad.at.x, 2.1, "Expected first copper layer to remain the summary X offset.");
  require_near(source_pad.at.y, 2.8, "Expected first copper layer to remain the summary Y offset.");

  const auto document = kicad_interop::parse_s_expr_document(export_gftp_from_json_source(source));
  const auto& root = document.expressions.front();
  const auto* stack = top_level_list_with_child_atom(root, "gpadstack", "name", "through-stack");
  require(stack != nullptr, "Expected exported through-pin stack.");
  require(child_list_with_child_atom(*stack, "design_layer", "name", "BEGIN LAYER") != nullptr &&
              child_list_with_child_atom(*stack, "design_layer", "name", "DEFAULT INTERNAL") != nullptr &&
              child_list_with_child_atom(*stack, "design_layer", "name", "END LAYER") != nullptr,
          "Expected through-pin TOP, INTERNAL and BOTTOM design layers.");
  const auto* top = child_list_with_child_atom(*stack, "design_layer", "name", "BEGIN LAYER");
  const auto* regular = top ? child_list(*top, "regularpad") : nullptr;
  const auto* rectangle = regular ? child_list(*regular, "rectangle") : nullptr;
  require(rectangle && number_at(*child_list(*rectangle, "offsetY"), 1) == 200000,
          "Expected GFTP padstack offset Y to use the flipped coordinate system.");
  const auto* pad = first_top_level_list(root, "pad");
  const auto* at = pad ? child_list(*pad, "at") : nullptr;
  require(at != nullptr, "Expected exported through-pin pad anchor.");
  require_near(number_at(*at, 1), 2.0, "Expected pad anchor to exclude the first copper X offset.");
  require_near(number_at(*at, 2), -3.0, "Expected pad anchor Y to be flipped exactly once.");

  const auto reparsed = kicad_interop::parse_kicad_footprint(document);
  const auto& reparsed_pad = reparsed.ir.footprints.front().pads.front();
  require_near(reparsed_pad.at.x, source_pad.at.x, "Expected GFTP reparse to restore pad X.");
  require_near(reparsed_pad.at.y, source_pad.at.y, "Expected GFTP reparse to restore pad Y.");

  auto wildcard_package = package.ir;
  auto& wildcard_footprint = wildcard_package.footprints.front();
  auto& wildcard_stack = wildcard_footprint.pad_stacks.front();
  wildcard_stack.layer_shapes.clear();
  wildcard_stack.layers = {"*.Cu", "*.Mask"};
  wildcard_footprint.pads.front().layers = wildcard_stack.layers;
  const kicad_interop::KicadFootprintAst ast{.root_token = "footprint"};
  const auto wildcard_export = kicad_interop::export_footprint_artifacts(
      ast, wildcard_package, {.formats = {"gftp-footprint"}, .filename = "wildcard-through"});
  require(wildcard_export.ok, "Expected supported plated wildcard-layer GFTP export.");
  const auto wildcard_root = kicad_interop::parse_s_expr_document(
      wildcard_export.artifacts.front().content).expressions.front();
  const auto* wildcard_stack_node = top_level_list_with_child_atom(
      wildcard_root, "gpadstack", "name", "through-stack");
  require(wildcard_stack_node &&
              child_list_with_child_atom(*wildcard_stack_node, "mask_layer", "type", "mask_solder_top") &&
              child_list_with_child_atom(*wildcard_stack_node, "mask_layer", "type", "mask_solder_bottom"),
          "Expected wildcard mask to expand to top and bottom solder masks.");
}

void exports_gftp_preserves_source_uuids_and_stabilizes_missing_uuids() {
  const std::string with_uuid = R"json({
    "LineSegment2D": [{"ID": "seg1", "StartPoint": {"X": 0, "Y": 0}, "EndPoint": {"X": 1, "Y": 0}}],
    "Polycurve2D": [{"ID": "curve1", "Curve": ["seg1"]}],
    "Rectangle": [{"ID": "rect1", "Position": {"X": 0, "Y": 0}, "Rotation": 0, "Width": 1, "Height": 2}],
    "Text2D": [{
      "ID": "text1",
      "uuid": "11111111-1111-4111-8111-111111111111",
      "Text": "REF**",
      "OriginPoint": {"X": 0, "Y": 0},
      "Rotation": 0,
      "FontSize": 1
    }],
    "FootprintAttribute": [{
      "ID": "attr1",
      "Layer": "TopSilkscreenLayer",
      "Key": "Designator",
      "Text": "text1",
      "Value": "REF**",
      "ValueVisible": true
    }],
    "FootprintLine": [{
      "ID": "line1",
      "uuid": "22222222-2222-4222-8222-222222222222",
      "Layer": "TopSilkscreenLayer",
      "LineWidth": 0.1,
      "Shape": "curve1"
    }],
    "PadShape": [{"ID": "shape1", "Shape": ["rect1"]}],
    "PadStack": [{
      "ID": "stack-id",
      "Name": "StackName",
      "PadStackType": "Surface",
      "LayerPadShape": [{"Layer": "TopLayer", "RegularPad": "shape1"}]
    }],
    "Pad": [{
      "ID": "pad1",
      "uuid": "33333333-3333-4333-8333-333333333333",
      "Location": {"X": 2, "Y": 3},
      "PadNumber": "1",
      "PadStack": "stack-id",
      "Rotation": 0
    }],
    "Footprint": [{"ID": "fp1", "Name": "minimal", "Pad": ["pad1"], "Shapes": ["line1", "attr1"]}]
  })json";

  const auto gftp = export_gftp_from_json_source(with_uuid);
  const auto document = kicad_interop::parse_s_expr_document(gftp);
  const auto& root = document.expressions.front();
  const auto* reference = top_level_list_with_atom(root, "fp_text", 1, "reference");
  const auto* line = first_top_level_list(root, "fp_line");
  const auto* pad = first_top_level_list(root, "pad");
  require(reference != nullptr && line != nullptr && pad != nullptr, "Expected minimal GFTP text, line and pad.");
  require(tstamp_value(*reference) == "11111111-1111-4111-8111-111111111111",
          "Expected GFTP text tstamp to preserve Text2D UUID.");
  require(tstamp_value(*line) == "22222222-2222-4222-8222-222222222222",
          "Expected GFTP line tstamp to preserve source UUID.");
  require(tstamp_value(*pad) == "33333333-3333-4333-8333-333333333333",
          "Expected GFTP pad tstamp to preserve source UUID.");
  const auto* stack = top_level_list_with_child_atom(root, "gpadstack", "name", "StackName");
  require(stack != nullptr, "Expected GFTP gpadstack to prefer DFOO PadStack.Name.");
  const auto* pad_stack_name = child_list(*pad, "padstack_name");
  require(pad_stack_name && pad_stack_name->items.size() > 1U && pad_stack_name->items[1].value == "StackName",
          "Expected GFTP padstack_name to match PadStack.Name.");

  const std::string without_uuid = R"json({
    "LineSegment2D": [{"ID": "seg1", "StartPoint": {"X": 0, "Y": 0}, "EndPoint": {"X": 1, "Y": 0}}],
    "Polycurve2D": [{"ID": "curve1", "Curve": ["seg1"]}],
    "Rectangle": [{"ID": "rect1", "Position": {"X": 0, "Y": 0}, "Rotation": 0, "Width": 1, "Height": 2}],
    "Text2D": [{"ID": "text1", "Text": "REF**", "OriginPoint": {"X": 0, "Y": 0}, "Rotation": 0, "FontSize": 1}],
    "FootprintAttribute": [{
      "ID": "attr1",
      "Layer": "TopSilkscreenLayer",
      "Key": "Designator",
      "Text": "text1",
      "Value": "REF**",
      "ValueVisible": true
    }],
    "FootprintLine": [{"ID": "line1", "Layer": "TopSilkscreenLayer", "LineWidth": 0.1, "Shape": "curve1"}],
    "PadShape": [{"ID": "shape1", "Shape": ["rect1"]}],
    "PadStack": [{"ID": "stack-id", "LayerPadShape": [{"Layer": "TopLayer", "RegularPad": "shape1"}]}],
    "Pad": [{"ID": "pad1", "Location": {"X": 2, "Y": 3}, "PadNumber": "1", "PadStack": "stack-id", "Rotation": 0}],
    "Footprint": [{"ID": "fp1", "Name": "minimal", "Pad": ["pad1"], "Shapes": ["line1", "attr1"]}]
  })json";
  const auto first = export_gftp_from_json_source(without_uuid);
  const auto second = export_gftp_from_json_source(without_uuid);
  require(first == second, "Expected missing UUID fallback to be stable across serializations.");
  const auto stable_document = kicad_interop::parse_s_expr_document(first);
  const auto& stable_root = stable_document.expressions.front();
  const auto* stable_reference = top_level_list_with_atom(stable_root, "fp_text", 1, "reference");
  const auto* stable_line = first_top_level_list(stable_root, "fp_line");
  const auto* stable_pad = first_top_level_list(stable_root, "pad");
  require(is_uuid_format(tstamp_value(*stable_reference)), "Expected stable reference tstamp UUID.");
  require(is_uuid_format(tstamp_value(*stable_line)), "Expected stable line tstamp UUID.");
  require(is_uuid_format(tstamp_value(*stable_pad)), "Expected stable pad tstamp UUID.");
  require(tstamp_value(*stable_line) != "line1" && tstamp_value(*stable_pad) != "pad1",
          "Expected stable UUID fallback to avoid raw record IDs.");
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

void parses_native_gftp_padstack_geometry_and_pad_reference() {
  const auto ast = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(R"gftp(
(footprint "0603L"
  (gpadstack (version 20240311) (generator Genesis)
    (type "smd")
    (name "SMD_R335X315P0S10")
    (units 5)
    (design_layer (name "BEGIN LAYER") (layer 0) (mappedname "TOP") (mappedlayer 0)
      (regularpad (rectangle (width 849884) (height 800100) (offsetX 0) (offsetY 0))))
    (mask_layer (type "mask_solder_top")
      (rectangle (width 900684) (height 850900) (offsetX 0) (offsetY 0)))
    (mask_layer (type "mask_past_top")
      (rectangle (width 849884) (height 800100) (offsetX 0) (offsetY 0))))
  (pad (padstack_name "SMD_R335X315P0S10") "1" (at -0.700024 0 90)))
)gftp"));

  const auto& footprint = ast.ir.footprints.front();
  require(footprint.pad_stacks.size() == 1U, "Expected one native GFTP pad stack.");
  require(footprint.pads.size() == 1U, "Expected one native GFTP pad.");
  const auto& stack = footprint.pad_stacks.front();
  const auto& pad = footprint.pads.front();
  require(stack.name == "SMD_R335X315P0S10", "Expected native GFTP pad stack name.");
  require_near(stack.size.x, 0.849884, "Expected native copper width in millimetres.");
  require_near(stack.size.y, 0.800100, "Expected native copper height in millimetres.");
  require(contains(stack.layers, "F.Cu") && contains(stack.layers, "F.Mask") && contains(stack.layers, "F.Paste"),
          "Expected native design and mask layers.");
  require(pad.number == "1", "Expected native pad number after padstack_name.");
  require(pad.pad_stack == "SMD_R335X315P0S10", "Expected native pad stack reference.");
  require(pad.type == "smd", "Expected native pad type from referenced stack.");
  require_near(pad.size.x, stack.size.x, "Expected referenced native pad width.");
  require_near(pad.size.y, stack.size.y, "Expected referenced native pad height.");

  const auto round_trip = kicad_interop::serialize_gftp_footprint_from_ir(ast.ir);
  require(round_trip.find("(design_layer") != std::string::npos, "Expected native design_layer on re-export.");
  require(round_trip.find("(type \"mask_solder_top\")") != std::string::npos,
          "Expected native solder mask layer on re-export.");
  require(round_trip.find("(width 900684)") != std::string::npos,
          "Expected native solder mask width on re-export.");
  require(round_trip.find("(type \"mask_past_top\")") != std::string::npos,
          "Expected native paste mask layer on re-export.");
  require(round_trip.find("(width 849884)") != std::string::npos,
          "Expected native paste width to follow the oracle.");
}

void parses_native_through_pin_drill() {
  const auto ast = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(R"gftp(
(footprint "PTH"
  (gpadstack (version 20240311) (generator Genesis)
    (type "through-pin") (name "PTH_C1063D807S10") (units 5)
    (design_layer (name "BEGIN LAYER") (layer 0) (mappedname "TOP") (mappedlayer 0)
      (regularpad (circle (diameter 2700020) (offsetX 0) (offsetY 0))))
    (design_layer (name "END LAYER") (layer 2) (mappedname "BOTTOM") (mappedlayer 127)
      (regularpad (circle (diameter 2700020) (offsetX 0) (offsetY 0))))
    (mask_layer (type "mask_solder_top") (circle (diameter 2750820) (offsetX 0) (offsetY 0)))
    (mask_layer (type "mask_solder_bottom") (circle (diameter 2750820) (offsetX 0) (offsetY 0)))
    (drill (type 0) (plating 0) (size 2050034 2050034) (positive 0) (negative 0)))
  (pad (padstack_name "PTH_C1063D807S10") "1" (at 0 0 0)))
)gftp"));

  const auto& stack = ast.ir.footprints.front().pad_stacks.front();
  const auto& pad = ast.ir.footprints.front().pads.front();
  require(stack.shape == "circle", "Expected native circle regular pad.");
  require_near(stack.size.x, 2.700020, "Expected native through-pin diameter.");
  require(stack.drill_diameter.has_value(), "Expected native drill size.");
  require_near(*stack.drill_diameter, 2.050034, "Expected native drill diameter in millimetres.");
  require(pad.type == "thru_hole" && pad.drill_diameter.has_value(),
          "Expected referenced pad to inherit through-hole data.");
  const auto round_trip = kicad_interop::serialize_gftp_footprint_from_ir(ast.ir);
  const auto round_trip_root = kicad_interop::parse_s_expr_document(round_trip).expressions.front();
  const auto* round_trip_stack = top_level_list_with_child_atom(
      round_trip_root, "gpadstack", "name", "PTH_C1063D807S10");
  const auto* round_trip_drill = round_trip_stack ? child_list(*round_trip_stack, "drill") : nullptr;
  const auto* round_trip_size = round_trip_drill ? child_list(*round_trip_drill, "size") : nullptr;
  require(round_trip_size != nullptr, "Expected native drill fields on re-export.");
  require_near(number_at(*round_trip_size, 1), 2050034, "Expected native drill width on re-export.");
  require_near(number_at(*round_trip_size, 2), 2050034, "Expected native drill height on re-export.");
}

void keeps_legacy_simplified_gpadstack_compatibility() {
  const auto ast = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(R"gftp(
(footprint "legacy"
  (gpadstack "legacy-stack" (shape rect) (size 1.2 0.8) (type "smd")
    (layers "TopLayer" "TopSolderMaskLayer" "TopPasteMaskLayer"))
  (pad "1" (at 0 0 0) (padstack_name "legacy-stack")))
)gftp"));
  const auto& stack = ast.ir.footprints.front().pad_stacks.front();
  const auto& pad = ast.ir.footprints.front().pads.front();
  require_near(stack.size.x, 1.2, "Expected legacy stack width.");
  require(stack.layers.size() == 3U, "Expected legacy stack layers.");
  require(pad.number == "1" && pad.pad_stack == "legacy-stack", "Expected legacy pad reference.");
}

void parses_native_square_oval_and_empty_mapped_names() {
  const auto ast = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(R"gftp(
(footprint "shape-variants"
  (gpadstack (type "smd") (name "square-stack") (units 5)
    (design_layer (name "BEGIN LAYER") (layer 0) (mappedname "") (mappedlayer -1)
      (regularpad (square (width 599948) (height 599948) (offsetX 0) (offsetY 0)))))
  (gpadstack (type "smd") (name "oval-stack") (units 5)
    (design_layer (name "END LAYER") (layer 2) (mappedname "") (mappedlayer -1)
      (regularpad (oval (width 254000) (height 812800) (offsetX 0) (offsetY 0)))))
)
)gftp"));

  const auto& square = ast.ir.footprints.front().pad_stacks[0];
  const auto& oval = ast.ir.footprints.front().pad_stacks[1];
  require(square.layers.front() == "F.Cu" && oval.layers.front() == "B.Cu",
          "Expected layer 0/2 fallback when mappedname is empty.");
  require(square.layer_shapes.front().shape == "square", "Expected native square geometry.");
  require(oval.layer_shapes.front().shape == "oval", "Expected native oval geometry.");
  require_near(square.size.x, 0.599948, "Expected native square width.");
  require_near(oval.size.y, 0.812800, "Expected native oval height.");
}

void ignores_incomplete_native_pad_geometry_without_crashing() {
  const auto ast = kicad_interop::parse_kicad_footprint(kicad_interop::parse_s_expr_document(R"gftp(
(footprint "incomplete"
  (gpadstack (type "smd") (name "bad-stack") (units 5)
    (design_layer (name "BEGIN LAYER") (layer 0) (mappedname "TOP") (mappedlayer 0)
      (regularpad (rectangle (height 1000000)))))
)
)gftp"));
  require(ast.ir.footprints.front().pad_stacks.front().layer_shapes.empty(),
          "Expected incomplete native geometry to be ignored safely.");
}

void blocks_unplated_drill_only_for_gftp_export() {
  kicad_interop::FootprintIR footprint;
  footprint.name = "NPTH";
  footprint.pads.push_back({.number = "1",
                            .type = "np_thru_hole",
                            .size = {.x = 2.0, .y = 2.0},
                            .shape = "circle",
                            .drill_diameter = 1.0,
                            .layers = {"*.Cu", "F.Mask", "B.Mask"}});
  const kicad_interop::FootprintPackageIR package{.footprints = {footprint}};
  const kicad_interop::KicadFootprintAst ast{.root_token = "footprint"};

  const auto gftp = kicad_interop::export_footprint_artifacts(
      ast, package, {.formats = {"gftp-footprint"}, .filename = "NPTH"});
  require(!gftp.ok && gftp.artifacts.empty(), "Expected unplated GFTP export to be blocked.");
  require(has_export_diagnostic_code(gftp, "UNSUPPORTED_GFTP_DRILL_PLATING"),
          "Expected explicit unplated GFTP diagnostic.");

  footprint.pads.front().drill_diameter.reset();
  const kicad_interop::FootprintPackageIR incomplete_npth{.footprints = {footprint}};
  const auto incomplete = kicad_interop::export_footprint_artifacts(
      ast, incomplete_npth, {.formats = {"gftp-footprint"}, .filename = "NPTH"});
  require(!incomplete.ok && has_export_diagnostic_code(incomplete, "UNSUPPORTED_GFTP_DRILL_PLATING"),
          "Expected explicit NPTH state to block even when drill size is incomplete.");

  footprint.pads.front().type = "smd";
  footprint.pads.front().shape = "roundrect";
  footprint.pads.front().layers = {"Edge.Cuts"};
  const kicad_interop::FootprintPackageIR unsupported{.footprints = {footprint}};
  const auto unsupported_gftp = kicad_interop::export_footprint_artifacts(
      ast, unsupported, {.formats = {"gftp-footprint"}, .filename = "unsupported"});
  require(!unsupported_gftp.ok && has_export_diagnostic_code(unsupported_gftp, "UNSUPPORTED_GFTP_PADSTACK"),
          "Expected unsupported GFTP shape/layer to return a blocking diagnostic.");

  kicad_interop::FootprintIR unplated_stack_footprint;
  unplated_stack_footprint.name = "unplated-stack";
  unplated_stack_footprint.pad_stacks.push_back({.name = "unplated-stack",
                                                 .type = "thru_hole",
                                                 .size = {.x = 2.0, .y = 2.0},
                                                 .shape = "circle",
                                                 .drill_plated = false,
                                                 .layers = {"*.Cu"}});
  const kicad_interop::FootprintPackageIR incomplete_unplated_stack{
      .footprints = {unplated_stack_footprint}};
  const auto unplated_stack = kicad_interop::export_footprint_artifacts(
      ast, incomplete_unplated_stack, {.formats = {"gftp-footprint"}, .filename = "unplated-stack"});
  require(!unplated_stack.ok &&
              has_export_diagnostic_code(unplated_stack, "UNSUPPORTED_GFTP_DRILL_PLATING"),
          "Expected unplated stack state to block even when drill size is incomplete.");

  kicad_interop::FootprintIR missing_drill_footprint;
  missing_drill_footprint.name = "missing-drill";
  missing_drill_footprint.pads.push_back({.number = "1",
                                         .type = "thru_hole",
                                         .size = {.x = 2.0, .y = 2.0},
                                         .shape = "circle",
                                         .layers = {"*.Cu"}});
  const kicad_interop::FootprintPackageIR missing_drill{.footprints = {missing_drill_footprint}};
  const auto missing_drill_gftp = kicad_interop::export_footprint_artifacts(
      ast, missing_drill, {.formats = {"gftp-footprint"}, .filename = "missing-drill"});
  require(!missing_drill_gftp.ok &&
              has_export_diagnostic_code(missing_drill_gftp, "UNSUPPORTED_GFTP_PADSTACK"),
          "Expected through-hole pad without drill geometry to be blocked.");

  auto mismatched_drill_footprint = missing_drill_footprint;
  mismatched_drill_footprint.name = "mismatched-drill";
  mismatched_drill_footprint.pad_stacks.push_back({.name = "smd-stack",
                                                   .type = "smd",
                                                   .size = {.x = 2.0, .y = 2.0},
                                                   .shape = "circle",
                                                   .layers = {"F.Cu"}});
  mismatched_drill_footprint.pads.front().pad_stack = "smd-stack";
  mismatched_drill_footprint.pads.front().drill_diameter = 1.0;
  const kicad_interop::FootprintPackageIR mismatched_drill{.footprints = {mismatched_drill_footprint}};
  const auto mismatched_drill_gftp = kicad_interop::export_footprint_artifacts(
      ast, mismatched_drill, {.formats = {"gftp-footprint"}, .filename = "mismatched-drill"});
  require(!mismatched_drill_gftp.ok &&
              has_export_diagnostic_code(mismatched_drill_gftp, "UNSUPPORTED_GFTP_PADSTACK"),
          "Expected referenced stack drill state to take precedence during GFTP preflight.");

  kicad_interop::FootprintIR id_reference_footprint;
  id_reference_footprint.name = "id-reference";
  id_reference_footprint.pad_stacks.push_back({.id = "stack-id",
                                               .name = "STACK_NAME",
                                               .type = "through-pin",
                                               .size = {.x = 2.0, .y = 2.0},
                                               .shape = "circle",
                                               .drill_diameter = 1.0,
                                               .layers = {"F.Cu", "*.Cu", "B.Cu"}});
  id_reference_footprint.pads.push_back({.number = "1",
                                         .pad_stack = "stack-id",
                                         .type = "thru_hole",
                                         .size = {.x = 2.0, .y = 2.0},
                                         .shape = "circle",
                                         .layers = {"F.Cu", "*.Cu", "B.Cu"}});
  const kicad_interop::FootprintPackageIR id_reference{.footprints = {id_reference_footprint}};
  const auto id_reference_gftp = kicad_interop::export_footprint_artifacts(
      ast, id_reference, {.formats = {"gftp-footprint"}, .filename = "id-reference"});
  require(id_reference_gftp.ok && id_reference_gftp.artifacts.size() == 1U,
          "Expected stack ID references to resolve to their exported stack name.");
  const auto& id_reference_content = id_reference_gftp.artifacts.front().content;
  require(id_reference_content.find("(padstack_name \"STACK_NAME\")") != std::string::npos &&
              id_reference_content.find("(name \"stack-id\")") == std::string::npos,
          "Expected pad references to use the actual exported stack name without a duplicate stack.");

  auto name_collision_footprint = id_reference_footprint;
  name_collision_footprint.name = "name-collision";
  name_collision_footprint.pad_stacks.insert(
      name_collision_footprint.pad_stacks.begin(),
      {.id = "STACK_NAME",
       .name = "OTHER_STACK",
       .type = "smd",
       .size = {.x = 1.0, .y = 1.0},
       .shape = "circle",
       .layers = {"F.Cu"}});
  name_collision_footprint.pads.front().pad_stack = "STACK_NAME";
  const kicad_interop::FootprintPackageIR name_collision{.footprints = {name_collision_footprint}};
  const auto name_collision_gftp = kicad_interop::export_footprint_artifacts(
      ast, name_collision, {.formats = {"gftp-footprint"}, .filename = "name-collision"});
  require(name_collision_gftp.ok && name_collision_gftp.artifacts.size() == 1U,
          "Expected exported stack names to take precedence over colliding stack IDs.");
  const auto& name_collision_content = name_collision_gftp.artifacts.front().content;
  require(name_collision_content.find("(name \"OTHER_STACK\")") != std::string::npos &&
              name_collision_content.find("(name \"STACK_NAME\")") != std::string::npos &&
              name_collision_content.find("(padstack_name \"STACK_NAME\")") != std::string::npos,
          "Expected both colliding stacks to remain and the pad to bind the exported-name match.");

  kicad_interop::FootprintIR mask_only_footprint;
  mask_only_footprint.name = "mask-only-drill";
  mask_only_footprint.pad_stacks.push_back({
      .name = "mask-only-drill",
      .type = "thru_hole",
      .size = {.x = 2.0, .y = 2.0},
      .shape = "circle",
      .drill_diameter = 1.0,
      .layers = {"F.Mask"},
      .layer_shapes = {{.layer = "F.Mask", .size = {.x = 2.0, .y = 2.0}, .shape = "circle"}},
  });
  mask_only_footprint.pads.push_back({.number = "1",
                                      .pad_stack = "mask-only-drill",
                                      .type = "thru_hole",
                                      .size = {.x = 2.0, .y = 2.0},
                                      .shape = "circle",
                                      .drill_diameter = 1.0,
                                      .layers = {"F.Mask"}});
  const kicad_interop::FootprintPackageIR mask_only{.footprints = {mask_only_footprint}};
  const auto mask_only_gftp = kicad_interop::export_footprint_artifacts(
      ast, mask_only, {.formats = {"gftp-footprint"}, .filename = "mask-only-drill"});
  require(!mask_only_gftp.ok &&
              has_export_diagnostic_code(mask_only_gftp, "UNSUPPORTED_GFTP_PADSTACK"),
          "Expected drilled stack without copper geometry to be blocked.");

  auto zero_copper_footprint = mask_only_footprint;
  zero_copper_footprint.name = "zero-copper";
  zero_copper_footprint.pad_stacks.front().name = "zero-copper";
  zero_copper_footprint.pad_stacks.front().layers = {"F.Cu", "B.Cu"};
  zero_copper_footprint.pad_stacks.front().layer_shapes = {
      {.layer = "F.Cu", .size = {.x = 0.0, .y = 2.0}, .shape = "circle"},
      {.layer = "B.Cu", .size = {.x = 2.0, .y = 2.0}, .shape = "circle"},
  };
  zero_copper_footprint.pads.front().pad_stack = "zero-copper";
  zero_copper_footprint.pads.front().layers = {"F.Cu", "B.Cu"};
  const kicad_interop::FootprintPackageIR zero_copper{.footprints = {zero_copper_footprint}};
  const auto zero_copper_gftp = kicad_interop::export_footprint_artifacts(
      ast, zero_copper, {.formats = {"gftp-footprint"}, .filename = "zero-copper"});
  require(!zero_copper_gftp.ok &&
              has_export_diagnostic_code(zero_copper_gftp, "UNSUPPORTED_GFTP_PADSTACK"),
          "Expected zero-sized layer geometry to be blocked before GFTP serialization.");

  const auto kicad = kicad_interop::export_footprint_artifacts(
      ast, package, {.formats = {"kicad-footprint"}, .filename = "NPTH"});
  require(kicad.ok, "Expected unplated drill to remain supported by KiCad export.");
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
TEST(Footprint, ExportsGftpPreservesSourceUuidsAndStabilizesMissingUuids) {
  exports_gftp_preserves_source_uuids_and_stabilizes_missing_uuids();
}
TEST(Footprint, ExportsMultilayerThroughPinWithConsistentOffsets) {
  exports_multilayer_through_pin_with_consistent_offsets();
}
TEST(Footprint, ParsesRohsGftpReferenceLayers) {
  parses_rohs_gftp_reference_layers();
}
TEST(Footprint, ParsesNativeGftpPadstackGeometryAndPadReference) {
  parses_native_gftp_padstack_geometry_and_pad_reference();
}
TEST(Footprint, ParsesNativeThroughPinDrill) { parses_native_through_pin_drill(); }
TEST(Footprint, KeepsLegacySimplifiedGpadstackCompatibility) {
  keeps_legacy_simplified_gpadstack_compatibility();
}
TEST(Footprint, ParsesNativeSquareOvalAndEmptyMappedNames) {
  parses_native_square_oval_and_empty_mapped_names();
}
TEST(Footprint, IgnoresIncompleteNativePadGeometryWithoutCrashing) {
  ignores_incomplete_native_pad_geometry_without_crashing();
}
TEST(Footprint, BlocksUnplatedDrillOnlyForGftpExport) {
  blocks_unplated_drill_only_for_gftp_export();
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
      parses_native_square_oval_and_empty_mapped_names, ignores_incomplete_native_pad_geometry_without_crashing,
      parses_dfoo_json_and_xml_into_footprint_ir, parses_extended_dfoo_geometry_subset,
      exports_dfoo_to_kicad_mod_and_reparses,
      exports_dfoo_to_gftp_s_expression, exports_multilayer_through_pin_with_consistent_offsets,
      exports_gftp_preserves_source_uuids_and_stabilizes_missing_uuids,
      parses_rohs_gftp_reference_layers, parses_native_gftp_padstack_geometry_and_pad_reference,
      parses_native_through_pin_drill, keeps_legacy_simplified_gpadstack_compatibility,
      blocks_unplated_drill_only_for_gftp_export,
      round_trips_kicad_mod_through_dfoo_json_and_xml, documents_dfoo_to_kicad_attribute_projection_boundary,
      reports_blocking_dfoo_diagnostics, routes_cli_footprint_convert_and_blocks_cross_kind);
}
#endif
