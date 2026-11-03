#pragma once

#include "disa_converter/symbol.hpp"
#include "disa_converter/disa.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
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
  std::string align = "Center";
  std::optional<TextEffects> effects;
  bool mirrored = false;
};

struct FootprintAttributeIR {
  std::string id;
  std::string key;
  std::string value;
  std::string layer;
  FootprintTextIR text;
  bool value_visible = true;
  std::string source_type = "FootprintAttribute";
  bool key_visible = false;
};

struct FootprintPropertyIR {
  std::string key;
  std::string value;
};

struct FootprintPadShapeIR {
  Point2D size;
  Point2D offset;
  std::string shape = "rect";
  std::string source_id;
  double rotation = 0.0;  // 局部几何角度，单位弧度。
  double chamfer_radius = 0.0;
  std::vector<Point2D> outline;  // custom 的闭合边界，坐标仍处于源焊盘栈坐标系。
  double approximation_error_mm = 0.0;  // 形状近似误差，须与最终放置量化合并计费。
  std::vector<std::vector<Point2D>> contours{};  // 热隔离负片的独立闭环，不得以连接线拼成一个面。
};

struct FootprintPadStackLayerIR {
  std::string layer;
  Point2D size;
  Point2D offset;
  std::string shape = "rect";
  bool regular_present = true;
  std::optional<FootprintPadShapeIR> thermal_pad;
  std::optional<FootprintPadShapeIR> anti_pad;
  std::string regular_source_id;
  double rotation = 0.0;  // 局部几何角度，单位弧度。
  double chamfer_radius = 0.0;
  std::vector<Point2D> outline;
  double approximation_error_mm = 0.0;
  std::vector<std::vector<Point2D>> contours{};
};

enum class FootprintDrillShape { Circle, Oval, Rectangle };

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
  Point2D drill_offset;
  FootprintDrillShape drill_shape = FootprintDrillShape::Circle;
  double drill_rotation = 0.0;  // 孔局部角度，单位弧度，与制造层共用放置坐标系。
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
  FootprintDrillShape drill_shape = FootprintDrillShape::Circle;
  double drill_rotation = 0.0;
};

struct FootprintLineIR {
  std::string id;
  std::optional<std::string> source_stamp;
  Point2D start;
  Point2D end;
  std::string layer;
  double width = 0.0;
  std::string source_id;
  std::optional<double> dot_radius;
};

struct FootprintKeepoutIR {
  std::string id;
  std::optional<std::string> source_stamp;
  std::string layer;
  std::string shape = "Polygon";
  std::vector<std::string> prohibited_options;
  std::vector<Point2D> outline;
  Point2D center;
  double radius = 0;
  std::string region_type = "Keepout";
  std::string source_type = "FootprintRegion";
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
  std::vector<FootprintKeepoutIR> keepouts;
  SemanticProperties semantics;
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

using DisaRectangleRecord = DisaSymbolRectangleRecord;
using DisaCircleRecord = DisaSymbolCircleRecord;
using DisaArcRecord = DisaSymbolArcRecord;
using DisaLineSegmentRecord = DisaSymbolLineSegmentRecord;
using DisaPolycurveRecord = DisaSymbolPolycurveRecord;

struct DisaStrokeRecord {
  std::string id;
  std::string curve;
  double width = 0.0;
};

struct DisaPolygonRecord {
  std::string id;
  std::string outline;
  std::vector<std::string> holes;
};

struct DisaDonutRecord {
  std::string id;
  Point2D center;
  double inner_radius = 0;
  double outer_radius = 0;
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
  std::optional<double> font_size;
  std::string font_definition;
  bool mirrored = false;
  bool hidden_attribute_only = false;
  TextGlyphs glyphs;
};

struct DisaFootprintAttributeRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string key;
  std::string value;
  std::string layer;
  std::string text;
  bool value_visible = true;
  std::string source_type = "FootprintAttribute";
  bool key_visible = false;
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
  std::optional<std::string> package_height_max = {};
};

struct DisaFootprintImageRecord {
  std::string id;
  std::optional<std::string> uuid;
  std::string layer;
  std::string board;
  std::vector<std::string> sources;
  std::optional<bool> keep_ratio;
  std::optional<bool> mirrored;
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
  std::vector<DisaSymbolEllipseRecord> ellipses;
  std::vector<DisaSymbolBezierRecord> beziers;
  std::vector<DisaSymbolEllipticArcRecord> elliptic_arcs;
  std::vector<DisaSymbolNgonRecord> ngons;
  std::vector<DisaStrokeRecord> strokes;
  std::vector<DisaPolygonRecord> polygons;
  std::vector<DisaDonutRecord> donuts;
  std::vector<DisaFootprintRegionRecord> regions;
  std::vector<DisaFootprintImageRecord> images;
  std::vector<DisaTextRecord> texts;
  std::vector<DisaFootprintAttributeRecord> attributes;
  std::vector<DisaFootprintLineRecord> lines;
  std::vector<DisaFontDefinitionRecord> fonts;
  std::unordered_map<std::string, SemanticProperties> semantic_properties;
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
                                                       std::vector<FootprintDiagnostic>& diagnostics,
                                                       std::size_t max_curve_segments = 4096);
bool has_blocking_footprint_diagnostic(const DisaFootprintPackage& package);
std::string serialize_gftp(const FootprintPackageIR& package, bool trailing_newline = true);
GftpExportResult export_gftp(const FootprintPackageIR& package, bool trailing_newline = true);

}  // namespace disa_converter
