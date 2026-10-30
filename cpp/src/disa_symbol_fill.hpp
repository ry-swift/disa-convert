#pragma once
#include "disa_symbol_geometry.hpp"

namespace disa_converter::detail {
bool patterned_fill(const DisaSymbolShapeRecord& source);
TextGlyphs project_symbol_fill(const DisaSymbolShapeRecord& source, const DisaSymbolMaps& maps,
                              std::size_t max_segments);
}
