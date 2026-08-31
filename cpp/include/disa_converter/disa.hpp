#pragma once

#include "disa_converter/symbol.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

namespace detail { struct DisaXmlDocument; }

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
};

struct DisaSubPartRecord {
  std::string name = "1";
  std::vector<std::string> shapes;
};

struct DisaSymbolAttributeRecord {
  std::string id;
  std::string key;
  std::string value;
  std::string text;
  bool value_visible = true;
};

struct DisaSymbolRecord {
  std::string id;
  std::string name;
  std::vector<DisaSubPartRecord> subparts;
};

struct DisaFontDefinitionRecord {
  std::string id;
  std::string align;
  std::string font_family;
  std::optional<bool> italic;
  std::optional<double> weight;
};

struct DisaSymbolTextRecord {
  std::string id;
  std::string font_definition;
  std::optional<double> font_size;
  Point2D origin;
  double rotation = 0.0;
  std::string text;
};

struct DisaSymbolTextShapeRecord {
  std::string id;
  std::string text;
};

struct DisaSymbolShapeRecord {
  std::string id;
  std::string shape;
  std::optional<double> line_width;
  std::optional<std::string> line_style;
  std::optional<std::string> fill_style;
  std::optional<bool> line_visible;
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
};

struct DisaSymbolArcRecord {
  std::string id;
  Point2D center;
  double radius = 0.0;
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaSymbolRectangleRecord {
  std::string id;
  Point2D position;
  double width = 0.0;
  double height = 0.0;
  double rotation = 0.0;
};

struct DisaSymbolPackage {
  std::string format_id;
  bool native_complete = true;
  std::shared_ptr<detail::DisaXmlDocument> source_ast;
  std::vector<DisaSymbolRecord> symbols;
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
  std::vector<DisaDiagnostic> diagnostics;
};

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source);
void validate_disa_symbol_package(DisaSymbolPackage& package);
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package);
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package);

}  // namespace disa_converter
