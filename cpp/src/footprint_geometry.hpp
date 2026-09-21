#pragma once

#include "disa_converter/footprint.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace disa_converter::detail {

std::string stamp_or_stable_uuid(const std::optional<std::string>& uuid, std::string_view footprint_name,
                                 std::string_view kind, std::string_view id);
std::optional<std::string> derived_stamp(const std::optional<std::string>& source_stamp,
                                         std::string_view suffix);
void append_region_lines(FootprintIR& footprint, const DisaFootprintRegionRecord& region,
                         const DisaFootprintRecordSet& records, const std::string& layer,
                         std::vector<FootprintDiagnostic>& diagnostics);
std::optional<Point2D> drill_size_from_stack(const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    std::vector<FootprintDiagnostic>& diagnostics);
void append_arc_segments(FootprintIR& footprint, const DisaArcRecord& arc, std::string owner_id,
                         std::optional<std::string> owner_stamp, std::string layer, double width, std::vector<FootprintDiagnostic>& diagnostics);
void append_circle_segments(FootprintIR& footprint, const DisaCircleRecord& circle, std::string owner_id,
                            std::optional<std::string> owner_stamp, std::string layer, double width, std::vector<FootprintDiagnostic>& diagnostics);
void append_polycurve_lines(FootprintIR& footprint, const DisaPolycurveRecord& polycurve,
                            const std::unordered_map<std::string, const DisaLineSegmentRecord*>& segments,
                            const std::unordered_map<std::string, const DisaArcRecord*>& arcs,
                            const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
                            std::string owner_id, std::optional<std::string> owner_stamp, std::string layer,
                            double width, std::vector<FootprintDiagnostic>& diagnostics);

}  // namespace disa_converter::detail
