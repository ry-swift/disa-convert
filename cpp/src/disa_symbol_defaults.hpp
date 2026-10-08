#pragma once

#include "disa_converter/symbol.hpp"

namespace disa_converter::detail {

void apply_required_symbol_properties(SymbolIR& symbol);
void project_subpart_properties(SymbolIR& symbol);
void apply_pin_display_options(SymbolIR& symbol);

}  // namespace disa_converter::detail
