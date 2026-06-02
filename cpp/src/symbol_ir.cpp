#include "kicad_interop/symbol.hpp"

#include <cstddef>
#include <string>

namespace kicad_interop {
namespace {

// IR id 采用可读路径而不是随机值，便于 stdout JSON、语义 diff 和 PC 侧日志指向同一领域对象。
// 名称里的 "/" 必须转义，否则会和 id 层级分隔符混淆。
std::string encode_id_segment(std::string_view segment) {
  std::string encoded;
  encoded.reserve(segment.size());
  for (const char ch : segment) {
    if (ch == '/') {
      encoded += "%2F";
    } else {
      encoded.push_back(ch);
    }
  }
  return encoded;
}

std::string symbol_id_for_name(std::string_view name) {
  return "symbol:" + encode_id_segment(name);
}

std::string unit_id_for_name(std::string_view symbol_id, std::string_view unit_name) {
  return std::string(symbol_id) + "/unit:" + encode_id_segment(unit_name);
}

std::string property_id(std::string_view symbol_id, std::string_view key) {
  return std::string(symbol_id) + "/property:" + encode_id_segment(key);
}

std::string graphic_id(std::string_view unit_id, const SymbolGraphicAst& graphic, std::size_t index) {
  return std::string(unit_id) + "/graphic:" + graphic.kind + ":" + std::to_string(index + 1U);
}

std::string pin_id(std::string_view unit_id, const SymbolPinAst& pin) {
  const auto number = pin.number.value_or("<unnumbered>");
  const auto name = pin.name.value_or("<unnamed>");
  return std::string(unit_id) + "/pin:" + encode_id_segment(number) + ":" + encode_id_segment(name);
}

std::optional<bool> effective_property_hidden(const SymbolPropertyAst& property) {
  // KiCad/GSch 可以把隐藏语义写在 property 级 hide，也可以写在 effects hide；IR 只暴露最终有效
  // 结果，调用方不需要重复理解两种源格式写法。
  if (property.hidden == true || (property.effects && property.effects->hidden == true)) {
    return true;
  }
  return property.hidden;
}

PropertyIR to_property_ir(const std::string& symbol_id, const SymbolPropertyAst& property) {
  return {
      .id = property_id(symbol_id, property.key),
      .key = property.key,
      .value = property.value,
      .at = property.at,
      .hidden = effective_property_hidden(property),
      .effects = property.effects,
  };
}

GraphicItemIR to_graphic_ir(const std::string& unit_id, const SymbolGraphicAst& graphic, std::size_t index) {
  // 图元 IR 暂时持有 AST 副本，因为当前阶段还没有把所有 KiCad 几何细节抽成独立领域模型；过早压扁
  // 会降低后续 source-preserving 和 diff 的信息量。
  return {.id = graphic_id(unit_id, graphic, index), .kind = graphic.kind, .ast = graphic};
}

PinIR to_pin_ir(const std::string& unit_id, const SymbolPinAst& pin) {
  return {
      .id = pin_id(unit_id, pin),
      .electrical_type = pin.electrical_type,
      .graphic_style = pin.graphic_style,
      .at = pin.at,
      .length = pin.length,
      .hidden = pin.hidden,
      .name = pin.name,
      .number = pin.number,
      .name_effects = pin.name_effects,
      .number_effects = pin.number_effects,
  };
}

SymbolUnitIR to_unit_ir(const std::string& symbol_id, std::string_view unit_name,
                        const std::vector<SymbolGraphicAst>& graphics,
                        const std::vector<SymbolPinAst>& pins) {
  const auto id = unit_id_for_name(symbol_id, unit_name);
  SymbolUnitIR unit{.id = id, .name = std::string(unit_name)};
  for (std::size_t index = 0; index < graphics.size(); ++index) {
    unit.graphics.push_back(to_graphic_ir(id, graphics[index], index));
  }
  for (const auto& pin : pins) {
    unit.pins.push_back(to_pin_ir(id, pin));
  }
  return unit;
}

SymbolIR to_symbol_ir(const SymbolAst& symbol) {
  const auto id = symbol_id_for_name(symbol.name);
  SymbolIR result{
      .id = id,
      .name = symbol.name,
      .extends_name = symbol.extends_name,
      .pin_names = symbol.pin_names,
      .pin_numbers = symbol.pin_numbers,
  };
  for (const auto& property : symbol.properties) {
    result.properties.push_back(to_property_ir(id, property));
  }
  // KiCad 允许 symbol 顶层直接出现 graphics/pins。IR 将它们提升为虚拟 unit，让后续 JSON、diff 和
  // exporter 只处理统一的 unit 路径。
  if (!symbol.graphics.empty() || !symbol.pins.empty()) {
    result.units.push_back(to_unit_ir(id, symbol.name, symbol.graphics, symbol.pins));
  }
  for (const auto& unit : symbol.units) {
    result.units.push_back(to_unit_ir(id, unit.name, unit.graphics, unit.pins));
  }
  return result;
}

}  // namespace

SymbolLibraryIR to_symbol_library_ir(const SymbolLibraryAst& library) {
  SymbolLibraryIR result{
      .version = library.version,
      .generator = library.generator,
      .generator_version = library.generator_version,
  };
  result.symbols.reserve(library.symbols.size());
  for (const auto& symbol : library.symbols) {
    result.symbols.push_back(to_symbol_ir(symbol));
  }
  return result;
}

}  // namespace kicad_interop
