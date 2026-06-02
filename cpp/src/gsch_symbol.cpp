#include "kicad_interop/symbol.hpp"

#include <string>

namespace kicad_interop {
namespace {

// GSch dialect 当前复用 KiCad typed AST 的子集。导出前先收集未知字段，是为了在没有 lossless 扩展
// 可兜底时提前阻断 KiCad-only 语义丢失，而不是等 serializer 末端才发现字段无处落盘。
void collect_unknown(std::vector<std::string>& entries, std::string_view path,
                     const std::vector<UnknownKiCadEntry>& unknown_entries, bool allow_property_id = false) {
  for (const auto& entry : unknown_entries) {
    if (allow_property_id && entry.head == "id") {
      continue;
    }
    entries.push_back(std::string(path) + "." + entry.head);
  }
}

void collect_effects_unknown(std::vector<std::string>& entries, std::string_view path,
                             const std::optional<TextEffects>& effects) {
  if (effects) {
    collect_unknown(entries, path, effects->unknown_entries);
  }
}

void collect_graphic_unknown(std::vector<std::string>& entries, std::string_view path,
                             const SymbolGraphicAst& graphic) {
  collect_unknown(entries, path, graphic.unknown_entries);
  if (graphic.stroke) collect_unknown(entries, std::string(path) + ".stroke", graphic.stroke->unknown_entries);
  if (graphic.fill) collect_unknown(entries, std::string(path) + ".fill", graphic.fill->unknown_entries);
  collect_effects_unknown(entries, std::string(path) + ".effects", graphic.effects);
}

void collect_pin_unknown(std::vector<std::string>& entries, std::string_view path, const SymbolPinAst& pin) {
  collect_unknown(entries, path, pin.unknown_entries);
  collect_effects_unknown(entries, std::string(path) + ".name.effects", pin.name_effects);
  collect_effects_unknown(entries, std::string(path) + ".number.effects", pin.number_effects);
}

void collect_unit_unknown(std::vector<std::string>& entries, std::string_view symbol_path,
                          const SymbolUnitAst& unit) {
  const auto unit_path = std::string(symbol_path) + ".unit[" + unit.name + "]";
  collect_unknown(entries, unit_path, unit.unknown_entries);
  for (std::size_t index = 0; index < unit.graphics.size(); ++index) {
    collect_graphic_unknown(entries, unit_path + ".graphic[" + std::to_string(index) + "]", unit.graphics[index]);
  }
  for (std::size_t index = 0; index < unit.pins.size(); ++index) {
    collect_pin_unknown(entries, unit_path + ".pin[" + std::to_string(index) + "]", unit.pins[index]);
  }
}

}  // namespace

std::vector<std::string> find_unsupported_gsch_unknown_entries(const SymbolLibraryAst& library) {
  std::vector<std::string> entries;
  collect_unknown(entries, "$", library.unknown_entries);
  for (const auto& symbol : library.symbols) {
    const auto symbol_path = "$.symbol[" + symbol.name + "]";
    collect_unknown(entries, symbol_path, symbol.unknown_entries);
    if (symbol.pin_names) collect_unknown(entries, symbol_path + ".pinNames", symbol.pin_names->unknown_entries);
    if (symbol.pin_numbers) collect_unknown(entries, symbol_path + ".pinNumbers", symbol.pin_numbers->unknown_entries);
    for (const auto& property : symbol.properties) {
      const auto property_path = symbol_path + ".property[" + property.key + "]";
      collect_unknown(entries, property_path, property.unknown_entries, true);
      collect_effects_unknown(entries, property_path + ".effects", property.effects);
    }
    for (std::size_t index = 0; index < symbol.graphics.size(); ++index) {
      collect_graphic_unknown(entries, symbol_path + ".graphic[" + std::to_string(index) + "]", symbol.graphics[index]);
    }
    for (std::size_t index = 0; index < symbol.pins.size(); ++index) {
      collect_pin_unknown(entries, symbol_path + ".pin[" + std::to_string(index) + "]", symbol.pins[index]);
    }
    for (const auto& unit : symbol.units) {
      collect_unit_unknown(entries, symbol_path, unit);
    }
  }
  return entries;
}

}  // namespace kicad_interop
