#pragma once

#include "footprint_geometry.hpp"

namespace disa_converter::detail {
void validate_thermal_contours(const std::vector<std::vector<Point2D>>& contours, std::size_t& work);
std::optional<FootprintPadShapeIR> project_thermal_pad_shape(const DisaPadShapeRecord& shape,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    std::vector<FootprintDiagnostic>& diagnostics);
}  // namespace disa_converter::detail
