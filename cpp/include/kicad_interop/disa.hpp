#pragma once

#include "kicad_interop/symbol.hpp"

#include <optional>
#include <string>
#include <vector>

namespace kicad_interop {

constexpr std::string_view kDisaSymbolPackageXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";

// DISA SymbolPackage 是外部对象池格式，JSON/XML 解析器先统一落到这个 DTO，再由
// disa_symbol_package.cpp 转成 SymbolLibraryIR，让格式安全细节和领域转换保持分层。
struct DisaDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct DisaPinRecord {
  std::string id;
  std::string electrical_type = "Power";
  KicadAt at;
  double length = 0.0;
  bool visible = true;
  std::string pin_shape;
  std::string name_attribute_id;
  std::string number_attribute_id;
  std::string name;
  std::string number;
  std::optional<TextEffects> name_effects;
  std::optional<TextEffects> number_effects;
};

struct DisaSubPartRecord {
  std::string name = "1";
  std::vector<std::string> shapes;
};

struct DisaToleranceRecord {
  std::optional<bool> is_zero;
  std::optional<double> limits_value;
  std::optional<std::string> tolerance_type;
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
  std::optional<bool> is_homogeneous;
  std::optional<std::string> purpose;
  std::optional<DisaToleranceRecord> tolerance;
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
  KicadPoint origin;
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
  KicadPoint start;
  KicadPoint end;
};

struct DisaSymbolPolycurveRecord {
  std::string id;
  std::vector<std::string> curves;
};

struct DisaSymbolCircleRecord {
  std::string id;
  KicadPoint center;
  double radius = 0.0;
};

struct DisaSymbolArcRecord {
  std::string id;
  KicadPoint center;
  double radius = 0.0;
  double start_angle = 0.0;
  double end_angle = 0.0;
};

struct DisaSymbolRectangleRecord {
  std::string id;
  KicadPoint position;
  double width = 0.0;
  double height = 0.0;
  double rotation = 0.0;
};

struct DisaSymbolPackage {
  std::string format_id;
  std::optional<LosslessSemanticSource> lossless_source;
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
  std::vector<DisaSymbolArcRecord> arcs;
  std::vector<DisaSymbolRectangleRecord> rectangles;
  std::vector<DisaDiagnostic> diagnostics;
};

DisaSymbolPackage parse_disa_symbol_package_json(std::string_view source);
DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source);
void validate_disa_symbol_package(DisaSymbolPackage& package);
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package);
std::string serialize_disa_symbol_package_json(const SymbolIR& symbol, int space = 2,
                                               bool trailing_newline = true,
                                               const std::optional<LosslessSemanticSource>& lossless_source =
                                                   std::nullopt);
std::string serialize_disa_symbol_package_xml(const SymbolIR& symbol, bool trailing_newline = true,
                                              const std::optional<LosslessSemanticSource>& lossless_source =
                                                  std::nullopt);
SymbolExportResult export_disa_symbol_artifacts(const SymbolLibraryIR& ir, const SymbolExportOptions& options,
                                                std::string_view format_id);
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package);

}  // namespace kicad_interop
