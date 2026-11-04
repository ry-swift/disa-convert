#pragma once

#include "footprint_geometry.hpp"

namespace disa_converter::detail {
FootprintPadShapeIR project_regular_pad_outline(const std::string& source_id,
    const std::string& reference, const DisaFootprintRecordSet& records,
    const DisaSymbolMaps& curves);
void normalize_regular_pad_axes(FootprintPadStackIR& stack,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& curves);
}  // namespace disa_converter::detail
