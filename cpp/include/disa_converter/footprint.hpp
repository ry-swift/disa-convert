#pragma once

#include "disa_converter/symbol.hpp"
#include "disa_converter/disa.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

struct FootprintDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct FootprintTextIR {
  std::string id;
  std::optional<std::string> source_stamp;
  std::string kind;
  std::string value;
  std::string layer;
  Placement2D at;
  double font_size = 1.0;
  bool hidden = false;
};

struct FootprintAttributeIR {
  std::string id;
  std::string key;
  std::string value;
  std::string layer;
  FootprintTextIR text;
  bool value_visible = true;
};

struct FootprintPropertyIR {
  std::string key;
  std::string value;
};

struct FootprintPadStackLayerIR {
  std::string layer;
  Point2D size;
  Point2D offset;
  std::string shape = "rect";
};

struct FootprintPadStackIR {
  std::string id;
  std::string name;
  std::string type;
  Point2D size;
  std::string shape = "rect";
  std::optional<Point2D> drill_size;
  bool drill_plated = true;
  std::vector<std::string> layers;
  std::vector<FootprintPadStackLayerIR> layer_shapes;
};

struct FootprintPadIR {
  std::string id;
  std::optional<std::string> source_stamp;
  std::string number;
  std::string pad_stack;
  std::string type = "smd";
  Placement2D at;
  Point2D size;
  std::string shape = "rect";
  std::optional<Point2D> drill_size;
  std::vector<std::string> layers;
};

struct FootprintLineIR {
  std::string id;
  std::optional<std::string> source_stamp;
  Point2D start;
  Point2D end;
  std::string layer;
  double width = 0.0;
};

struct FootprintIR {
  std::string id;
  std::string name;
  std::string value;
  std::string reference;
  std::vector<FootprintPadStackIR> pad_stacks;
  std::vector<FootprintPadIR> pads;
  std::vector<FootprintLineIR> lines;
  std::vector<FootprintAttributeIR> attributes;
  std::vector<FootprintPropertyIR> properties;
};

struct FootprintPackageIR {
  std::vector<FootprintIR> footprints;
};

struct DisaLayerPadShapeRecord {
  std::string layer;
  std::string regular_pad;
  std::string thermal_pad;
  std::string anti_pad;
};

struct DisaDrillFigureRecord {
  std::string type, characters;
  double width = 0, height = 0;
};
struct DisaDrillRecord {
  std::string hole_shape;
  bool plated = true;
  std::vector<Point2D> positions;
  std::optional<Point2D> hole_tolerance;
  std::optional<DisaDrillFigureRecord> figure;
};

struct DisaPadStackRecord {
  std::string id;
  std::string name;
  std::string pad_stack_type;
  std::vector<DisaLayerPadShapeRecord> layer_pad_shapes;
  std::optional<DisaDrillRecord> drill;
};

struct DisaPadShapeRecord {
  std::string id;
  std::vector<std::string> shapes;
};

struct DisaRectangleRecord {
  std::string id;
  Point2D position;
  double width = 0.0;
  double height = 0.0;
  double rotation = 0.0;
};

struct DisaCircleRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
};

struct DisaArcRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaLineSegmentRecord {
  std::string id;
  Point2D start;
  Point2D end;
};

struct DisaPolycurveRecord {
  std::string id;
  std::vector<std::string> curves;
};

struct DisaPolygonRecord {
  std::string id;
  std::string outline;
  std::vector<std::string> holes;
};

struct DisaFootprintRegionRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string layer;
  std::string region_type;
  std::string shape;
  std::vector<std::string> prohibited_options;
};

struct DisaTextRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string text;
  Placement2D at;
  double font_size = 1.0;
  std::string font_definition;
};

struct DisaFootprintAttributeRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string key;
  std::string value;
  std::string layer;
  std::string text;
  bool value_visible = true;
};

struct DisaFootprintLineRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string layer;
  std::string shape;
  double width = 0.0;
};

struct DisaPadRecord {
  std::string id;
  std::optional<std::string> uuid;
  Point2D location;
  std::string number;
  std::string pad_stack;
  double rotation = 0.0;
};

struct DisaFootprintRecord {
  std::string id;
  std::string name;
  std::vector<std::string> pads;
  std::vector<std::string> shapes;
};

struct DisaFootprintRecordSet {
  std::vector<DisaFootprintRecord> footprints;
  std::vector<DisaPadRecord> pads;
  std::vector<DisaPadStackRecord> pad_stacks;
  std::vector<DisaPadShapeRecord> pad_shapes;
  std::vector<DisaRectangleRecord> rectangles;
  std::vector<DisaCircleRecord> circles;
  std::vector<DisaArcRecord> arcs;
  std::vector<DisaLineSegmentRecord> line_segments;
  std::vector<DisaPolycurveRecord> polycurves;
  std::vector<DisaPolygonRecord> polygons;
  std::vector<DisaFootprintRegionRecord> regions;
  std::vector<DisaTextRecord> texts;
  std::vector<DisaFootprintAttributeRecord> attributes;
  std::vector<DisaFootprintLineRecord> lines;
  std::vector<DisaFontDefinitionRecord> fonts;
};

struct DisaFootprintPackage {
  std::string format_id;
  FootprintPackageIR ir;
  std::vector<FootprintDiagnostic> diagnostics;
};

struct GftpExportResult {
  bool ok = false;
  std::string content;
  std::vector<FootprintDiagnostic> diagnostics;
};

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source);
FootprintPackageIR footprint_package_from_disa_records(const DisaFootprintRecordSet& records,
                                                       std::vector<FootprintDiagnostic>& diagnostics);
bool has_blocking_footprint_diagnostic(const DisaFootprintPackage& package);
std::string serialize_gftp(const FootprintPackageIR& package, bool trailing_newline = true);
GftpExportResult export_gftp(const FootprintPackageIR& package, bool trailing_newline = true);

}  // namespace disa_converter
