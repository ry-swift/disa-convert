#pragma once

#include "disa_converter/footprint.hpp"
#include "disa_symbol_geometry.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace disa_converter::detail {

inline constexpr double kPadApproximationTolerance = 0.005;

std::string stamp_or_stable_uuid(const std::optional<std::string>& uuid, std::string_view footprint_name,
                                 std::string_view kind, std::string_view id);
std::optional<std::string> derived_stamp(const std::optional<std::string>& source_stamp,
                                         std::string_view suffix);
struct LegacyPadNormalization {
  const DisaRectangleRecord* rectangle = nullptr;
  bool restore_circle = false;
  std::optional<Point2D> common_shift = std::nullopt;
  std::optional<double> rounded_radius = std::nullopt;
};
LegacyPadNormalization legacy_pad_normalization(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaPadShapeRecord*>& shapes,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles);
std::optional<FootprintPadShapeIR> project_pad_shape(const DisaPadShapeRecord& shape,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    const std::unordered_map<std::string, const DisaStrokeRecord*>& strokes,
    const DisaSymbolMaps& curves,
    const DisaFootprintRecordSet& records,
    std::vector<FootprintDiagnostic>& diagnostics, bool approximate_regular_pad = false,
    std::optional<double> legacy_rounded_radius = std::nullopt);
std::optional<FootprintPadShapeIR> project_drill_shape(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    const DisaSymbolMaps& curves, std::vector<FootprintDiagnostic>& diagnostics);
std::string_view drill_shape_name(FootprintDrillShape shape);
struct FootprintPadFrame {
  Point2D center;
  double rotation = 0.0;
  bool shape_offsets = false;
};
std::optional<FootprintPadFrame> common_pad_stack_frame(const FootprintPadStackIR& stack);
Point2D native_pad_shape_offset(Point2D offset, FootprintPadFrame frame);
std::vector<Point2D> native_pad_polygon(const std::vector<Point2D>& outline, FootprintPadFrame frame);
void validate_native_pad_precision(const FootprintPadIR& pad, const FootprintPadStackIR* stack,
                                   FootprintPadFrame frame);
void append_footprint_curve_lines(FootprintIR& footprint, const std::string& reference,
    const DisaSymbolMaps& maps, const std::string& owner_id, const std::optional<std::string>& owner_stamp,
    const std::string& layer, double width, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_curve_segments, std::size_t& projected_identity_bytes);
}  // namespace disa_converter::detail
