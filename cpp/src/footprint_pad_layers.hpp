#pragma once

#include "disa_converter/footprint.hpp"

namespace disa_converter::detail {
std::optional<std::vector<DisaLayerPadShapeRecord>> merge_disa_pad_layer_roles(
    const DisaPadStackRecord& stack, std::vector<FootprintDiagnostic>& diagnostics);
}  // namespace disa_converter::detail
