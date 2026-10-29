#pragma once

#include "disa_converter/disa.hpp"

#include <string_view>

namespace disa_converter::detail {
bool supported_text_align(std::string_view align);
std::optional<TextEffects> project_disa_text_effects(std::optional<double> size,
                                                    const DisaFontDefinitionRecord* definition,
                                                    bool hidden_dimensions = false);
}  // namespace disa_converter::detail
