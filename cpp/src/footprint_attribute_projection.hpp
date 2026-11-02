#pragma once

#include "disa_converter/footprint.hpp"

namespace disa_converter::detail {
std::optional<FootprintTextIR> project_footprint_attribute_text(
    const DisaFootprintAttributeRecord& attribute, const DisaTextRecord* source,
    const DisaFontDefinitionRecord* definition, FootprintIR& footprint,
    std::vector<FootprintDiagnostic>& diagnostics, std::size_t& projected_identity_bytes);
}  // namespace disa_converter::detail
