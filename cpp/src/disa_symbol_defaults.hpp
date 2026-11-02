#pragma once

#include "disa_converter/symbol.hpp"
#include "disa_converter/disa.hpp"
#include <unordered_map>

namespace disa_converter::detail {

void apply_required_symbol_properties(SymbolIR& symbol);
struct DisaSymbolMaps;
std::unordered_map<std::string, std::string> common_subpart_properties(
    const DisaSymbolRecord& symbol, const DisaSymbolMaps& maps);
void project_subpart_properties(SymbolIR& symbol, const std::unordered_map<std::string, std::string>& common);
void apply_pin_display_options(SymbolIR& symbol);

}  // namespace disa_converter::detail
