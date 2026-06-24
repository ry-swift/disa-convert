#include "ir_json_writer.hpp"

#include "kicad_interop/symbol.hpp"

#include <string_view>

namespace kicad_interop {
namespace {

// Symbol IR JSON 是 PC stdout/document 的稳定业务投影，不是 KiCad 文件的无损 JSON 表示。手写 writer
// 只输出存在的字段，避免 null 噪音和字段顺序漂移改变调用方已经建立的合同。
using detail::JsonWriter;
using detail::write_at_field;
using detail::write_effects_field;
using detail::write_fill_field;
using detail::write_point_field;
using detail::write_point_object;
using detail::write_stroke_field;

bool has_pin_display_options(const PinDisplayOptions& options) {
  return options.hidden || options.offset;
}

void write_pin_display_field(JsonWriter& json, std::string_view key, const std::optional<PinDisplayOptions>& options) {
  if (!options || !has_pin_display_options(*options)) return;
  json.begin_object_field(key);
  if (options->hidden) json.bool_field("hidden", *options->hidden);
  if (options->offset) json.number_field("offset", *options->offset);
  json.end_object();
}

void write_property(JsonWriter& json, const PropertyIR& property) {
  json.begin_object_element();
  json.string_field("id", property.id);
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  write_at_field(json, "at", property.at);
  if (property.hidden) json.bool_field("hidden", *property.hidden);
  write_effects_field(json, "effects", property.effects);
  json.end_object();
}

void write_graphic(JsonWriter& json, const GraphicItemIR& graphic) {
  json.begin_object_element();
  json.string_field("id", graphic.id);
  json.string_field("kind", graphic.kind);
  write_stroke_field(json, graphic.ast.stroke);
  write_fill_field(json, graphic.ast.fill);
  write_effects_field(json, "effects", graphic.ast.effects);
  write_point_field(json, "start", graphic.ast.start);
  write_point_field(json, "end", graphic.ast.end);
  write_point_field(json, "center", graphic.ast.center);
  write_point_field(json, "mid", graphic.ast.mid);
  if (graphic.ast.radius) json.number_field("radius", *graphic.ast.radius);
  if (!graphic.ast.points.empty()) {
    json.begin_array_field("points");
    for (const auto& point : graphic.ast.points) {
      json.begin_object_element();
      write_point_object(json, point);
      json.end_object();
    }
    json.end_array();
  }
  if (graphic.ast.value) json.string_field("value", *graphic.ast.value);
  write_at_field(json, "at", graphic.ast.at);
  json.end_object();
}

void write_pin(JsonWriter& json, const PinIR& pin) {
  json.begin_object_element();
  json.string_field("id", pin.id);
  json.string_field("electricalType", pin.electrical_type);
  json.string_field("graphicStyle", pin.graphic_style);
  write_at_field(json, "at", pin.at);
  if (pin.length) json.number_field("length", *pin.length);
  if (pin.hidden) json.bool_field("hidden", *pin.hidden);
  if (pin.name) json.string_field("name", *pin.name);
  if (pin.number) json.string_field("number", *pin.number);
  write_effects_field(json, "nameEffects", pin.name_effects);
  write_effects_field(json, "numberEffects", pin.number_effects);
  write_at_field(json, "nameAt", pin.name_at);
  write_at_field(json, "numberAt", pin.number_at);
  json.end_object();
}

void write_unit(JsonWriter& json, const SymbolUnitIR& unit) {
  json.begin_object_element();
  json.string_field("id", unit.id);
  json.string_field("name", unit.name);
  json.begin_array_field("graphics");
  for (const auto& graphic : unit.graphics) write_graphic(json, graphic);
  json.end_array();
  json.begin_array_field("pins");
  for (const auto& pin : unit.pins) write_pin(json, pin);
  json.end_array();
  json.end_object();
}

void write_symbol(JsonWriter& json, const SymbolIR& symbol) {
  json.begin_object_element();
  json.string_field("id", symbol.id);
  json.string_field("name", symbol.name);
  if (symbol.extends_name) json.string_field("extends", *symbol.extends_name);
  json.begin_array_field("properties");
  for (const auto& property : symbol.properties) write_property(json, property);
  json.end_array();
  json.begin_array_field("units");
  for (const auto& unit : symbol.units) write_unit(json, unit);
  json.end_array();
  write_pin_display_field(json, "pinNames", symbol.pin_names);
  write_pin_display_field(json, "pinNumbers", symbol.pin_numbers);
  json.end_object();
}

}  // namespace

std::string serialize_symbol_library_json(const SymbolLibraryIR& library, int space, bool trailing_newline) {
  JsonWriter json(space);
  json.begin_object();
  if (library.version) json.number_field("version", *library.version);
  if (library.generator) json.string_field("generator", *library.generator);
  if (library.generator_version) json.string_field("generatorVersion", *library.generator_version);
  json.begin_array_field("symbols");
  for (const auto& symbol : library.symbols) {
    write_symbol(json, symbol);
  }
  json.end_array();
  json.end_object();
  json.finish_newline(trailing_newline);
  return json.str();
}

}  // namespace kicad_interop
