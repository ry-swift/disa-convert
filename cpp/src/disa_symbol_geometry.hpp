#pragma once
#include "disa_converter/disa.hpp"
#include <unordered_map>

namespace disa_converter::detail {
struct DisaSymbolMaps {
  std::unordered_map<std::string, const DisaPinRecord*> pins;
  std::unordered_map<std::string, const DisaSymbolAttributeRecord*> attributes;
  std::unordered_map<std::string, const DisaFontDefinitionRecord*> fonts;
  std::unordered_map<std::string, const DisaSymbolTextRecord*> texts;
  std::unordered_map<std::string, const DisaSymbolTextShapeRecord*> symbol_texts;
  std::unordered_map<std::string, const DisaSymbolShapeRecord*> symbol_shapes;
  std::unordered_map<std::string, const DisaSymbolLineSegmentRecord*> line_segments;
  std::unordered_map<std::string, const DisaSymbolPolycurveRecord*> polycurves;
  std::unordered_map<std::string, const DisaSymbolCircleRecord*> circles;
  std::unordered_map<std::string, const DisaSymbolEllipseRecord*> ellipses;
  std::unordered_map<std::string, const DisaSymbolArcRecord*> arcs;
  std::unordered_map<std::string, const DisaSymbolRectangleRecord*> rectangles;
  std::unordered_map<std::string, const DisaSymbolBezierRecord*> beziers;
};
std::optional<SymbolGraphic> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
    const DisaSymbolMaps& maps, std::vector<DisaDiagnostic>* diagnostics, std::string path);
}  // namespace disa_converter::detail
