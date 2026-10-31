#pragma once

#include "disa_converter/symbol.hpp"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace disa_converter {

inline constexpr std::string_view kDisaSymbolPackageXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";

struct DisaDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct DisaPinRecord {
  std::string id;
  std::string electrical_type = "Power";
  Placement2D at;
  double length = 0.0;
  bool visible = true;
  std::string pin_shape;
  std::string name_attribute_id;
  std::string number_attribute_id;
  std::string name;
  std::string number;
  std::vector<std::string> attributes;
};

struct DisaSubPartRecord {
  std::string name = "1";
  std::vector<std::string> shapes;
  std::optional<std::string> mode;
};

struct DisaSymbolAttributeRecord {
  std::string id;
  std::string key;
  std::string value;
  std::string text;
  bool value_visible = true;
  std::vector<double> fill_color;
};

struct DisaSymbolRecord {
  std::string id;
  std::string name;
  std::vector<DisaSubPartRecord> subparts;
  std::string purpose;
  std::optional<bool> homogeneous;
};

struct DisaFontDefinitionRecord {
  std::string id;
  std::string align;
  std::string font_family;
  std::optional<bool> italic;
  std::optional<double> weight;
  std::optional<double> width;
  std::optional<double> char_space;
  std::optional<double> line_space;
};

struct DisaSymbolTextRecord {
  std::string id;
  std::string font_definition;
  std::optional<double> font_size;
  Point2D origin;
  double rotation = 0.0;
  std::string text;
  TextGlyphs glyphs;
};

struct DisaSymbolTextShapeRecord {
  std::string id;
  std::string text;
  std::vector<double> fill_color;
};

struct DisaSymbolAttachmentRecord {
  std::string id;
  std::string board;
  std::string source;
  bool mirror = false;
  bool keep_ratio = false;
};

struct DisaSymbolShapeRecord {
  std::string id;
  std::string shape;
  std::optional<double> line_width;
  std::optional<std::string> line_style;
  std::optional<std::string> fill_style;
  std::optional<bool> line_visible;
  std::optional<bool> fill_visible;
  std::vector<double> line_color;
  std::vector<double> fill_color;
  std::optional<double> fill_line_width;
};

struct DisaSymbolLineSegmentRecord {
  std::string id;
  Point2D start;
  Point2D end;
};

struct DisaSymbolPolycurveRecord {
  std::string id;
  std::vector<std::string> curves;
};

struct DisaSymbolBezierRecord {
  std::string id;
  std::vector<Point2D> points;
};

struct DisaSymbolCircleRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
};

struct DisaSymbolEllipseRecord {
  std::string id;
  Point2D center;
  double radius_x = 0.0;
  double radius_y = 0.0;
  Point2D axis_x{1.0, 0.0};
};

struct DisaSymbolArcRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaSymbolEllipticArcRecord {
  std::string id;
  Point2D center;
  double radius_x = 0.0;
  double radius_y = 0.0;
  Point2D axis_x{1.0, 0.0};
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaSymbolNgonRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
  double sides = 0.0;
  double rotation = 0.0;
  bool inscribed = true;
};

enum class DisaRectangleCorner { Sharp, Elliptic, LineSegment };

struct DisaSymbolRectangleRecord {
  std::string id;
  Point2D position;
  double width = 0.0;
  double height = 0.0;
  double rotation = 0.0;
  double chamfer_x = 0.0;
  double chamfer_y = 0.0;
  std::array<DisaRectangleCorner, 4> corners{};  // 左上、右上、右下、左下；未声明的角保持直角。
};

struct DisaSymbolPackage {
  std::string format_id;
  std::vector<DisaSymbolRecord> symbols;
  std::vector<DisaSymbolAttachmentRecord> attachments;
  std::vector<DisaPinRecord> pins;
  std::vector<DisaSymbolAttributeRecord> attributes;
  std::vector<DisaFontDefinitionRecord> font_definitions;
  std::vector<DisaSymbolTextRecord> texts;
  std::vector<DisaSymbolTextShapeRecord> symbol_texts;
  std::vector<DisaSymbolShapeRecord> symbol_shapes;
  std::vector<DisaSymbolLineSegmentRecord> line_segments;
  std::vector<DisaSymbolPolycurveRecord> polycurves;
  std::vector<DisaSymbolCircleRecord> circles;
  std::vector<DisaSymbolEllipseRecord> ellipses;
  std::vector<DisaSymbolArcRecord> arcs;
  std::vector<DisaSymbolRectangleRecord> rectangles;
  std::vector<DisaSymbolBezierRecord> beziers;
  std::vector<DisaSymbolEllipticArcRecord> elliptic_arcs;
  std::vector<DisaSymbolNgonRecord> ngons;
  std::vector<DisaDiagnostic> diagnostics;
  std::unordered_map<std::string, SemanticProperties> semantic_properties;
};

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source);
void validate_disa_symbol_package(DisaSymbolPackage& package, std::size_t max_curve_segments = 4096);
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package);
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package, std::size_t max_curve_segments = 4096);

}  // namespace disa_converter
