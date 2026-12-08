#pragma once

#include "disa_converter/symbol.hpp"
#include "disa_converter/disa.hpp"
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace disa_converter::detail {

struct DisaSymbolMaps;
bool parent_property(std::string_view key);
std::vector<DisaSubPartRecord> symbol_subparts(const DisaSymbolRecord& symbol, const DisaSymbolPackage& package);
struct SymbolValue {
  const std::string& value;
  const DisaSymbolAttributeRecord* field;
};
SymbolValue symbol_value(const DisaSymbolRecord& symbol, const std::vector<DisaSubPartRecord>& subparts,
                         const DisaSymbolMaps& maps, const std::unordered_set<std::string>& pin_attributes);
void apply_required_symbol_properties(SymbolIR& symbol, const std::string& value);
std::unordered_map<std::string, std::string> common_subpart_properties(
    const DisaSymbolRecord& symbol, const DisaSymbolMaps& maps);
void project_subpart_properties(SymbolIR& symbol, const std::unordered_map<std::string, std::string>& common);
void apply_pin_display_options(SymbolIR& symbol);

}  // namespace disa_converter::detail
