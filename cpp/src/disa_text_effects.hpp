#pragma once

#include "disa_converter/disa.hpp"

#include <string_view>

namespace disa_converter::detail {
bool supported_text_align(std::string_view align);
bool numbered_footprint_font(std::string_view family);
bool stroke_font_weight(std::string_view family, double weight, bool footprint = false);
std::optional<TextEffects> project_disa_text_effects(std::optional<double> size,
                                                    const DisaFontDefinitionRecord* definition,
                                                    bool hidden_dimensions = false,
                                                    bool footprint = false);
}  // namespace disa_converter::detail
