#pragma once
#include "disa_converter/disa.hpp"
#include <unordered_map>

namespace disa_converter::detail {
struct DisaSymbolMaps;
std::optional<Point2D> point_curve_center(const std::string& reference, const DisaSymbolMaps& maps,
                                         std::size_t& work, std::size_t depth = 0);
struct DisaSymbolMaps {
  std::unordered_map<std::string, const DisaPinRecord*> pins;
  std::unordered_map<std::string, const DisaSymbolAttributeRecord*> attributes;
  std::unordered_map<std::string, const DisaFontDefinitionRecord*> fonts;
  std::unordered_map<std::string, const DisaSymbolTextRecord*> texts;
  std::unordered_map<std::string, const DisaSymbolTextShapeRecord*> symbol_texts;
  std::unordered_map<std::string, const DisaSymbolShapeRecord*> symbol_shapes;
  std::unordered_map<std::string, const DisaSymbolAttachmentRecord*> attachments;
  std::unordered_map<std::string, const DisaSymbolLineSegmentRecord*> line_segments;
  std::unordered_map<std::string, const DisaSymbolPolycurveRecord*> polycurves;
  std::unordered_map<std::string, const DisaSymbolCircleRecord*> circles;
  std::unordered_map<std::string, const DisaSymbolEllipseRecord*> ellipses;
  std::unordered_map<std::string, const DisaSymbolArcRecord*> arcs;
  std::unordered_map<std::string, const DisaSymbolRectangleRecord*> rectangles;
  std::unordered_map<std::string, const DisaSymbolBezierRecord*> beziers;
  std::unordered_map<std::string, const DisaSymbolEllipticArcRecord*> elliptic_arcs;
  std::unordered_map<std::string, const DisaSymbolNgonRecord*> ngons;
  std::size_t max_curve_segments = 4096;
};
struct CurveEndpoint {
  std::optional<double> computed_scale;
  bool source_zero_line = false;
  std::optional<Point2D> anchor;
};
CurveEndpoint curve_endpoint(const std::string& reference, const DisaSymbolMaps& maps,
                             std::size_t& remaining_work, bool first, std::size_t depth = 0);
void validate_symbol_fidelity(DisaSymbolPackage& package, const DisaSymbolMaps& maps);
bool is_linear_symbol_curve(const std::string& reference, const DisaSymbolMaps& maps,
                            std::size_t& remaining_work, std::size_t depth = 0);
std::vector<Point2D> sample_symbol_curve(const std::string& reference, const DisaSymbolMaps& maps,
                                        std::size_t max_curve_segments, std::size_t depth = 0,
                                        std::size_t* remaining_work = nullptr,
                                        bool* closed_seams_normalized = nullptr,
                                        double chord_error = 0.0009);
std::vector<Point2D> ngon_points(const DisaSymbolNgonRecord& ngon, std::size_t max_curve_segments);
std::optional<SymbolGraphic> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
    const DisaSymbolMaps& maps, std::vector<DisaDiagnostic>* diagnostics, std::string path,
    std::size_t max_curve_segments = 4096);
}  // namespace disa_converter::detail
