#include "ir_json_writer.hpp"

#include "kicad_interop/schematic.hpp"

#include <string_view>

namespace kicad_interop {
namespace {
// Schematic IR JSON 为 PC 侧 inspect/import 提供可读投影，覆盖当前支持的连接节点、嵌入符号和图纸
// 结构摘要。它故意不输出 unknown_entries，避免调用方把 JSON 投影当作可无损回写的编辑格式。
using detail::JsonWriter;
using detail::write_at_field;
using detail::write_color_field;
using detail::write_fill_field;
using detail::write_point_field;
using detail::write_point_object;
using detail::write_stroke_field;

void write_effects_field(JsonWriter& json, const std::optional<TextEffects>& effects) {
  detail::write_effects_field(json, "effects", effects);
}

void write_property(JsonWriter& json, const PropertyIR& property) {
  json.begin_object_element();
  json.string_field("id", property.id);
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  write_at_field(json, "at", property.at);
  if (property.hidden) json.bool_field("hidden", *property.hidden);
  write_effects_field(json, property.effects);
  json.end_object();
}
void write_properties_field(JsonWriter& json, const std::vector<PropertyIR>& properties) {
  json.begin_array_field("properties");
  for (const auto& property : properties) write_property(json, property);
  json.end_array();
}
void write_symbol(JsonWriter& json, const SymbolIR& symbol) {
  json.begin_object_element();
  json.string_field("id", symbol.id);
  json.string_field("name", symbol.name);
  if (symbol.extends_name) json.string_field("extends", *symbol.extends_name);
  write_properties_field(json, symbol.properties);
  json.begin_array_field("units");
  for (const auto& unit : symbol.units) {
    json.begin_object_element();
    json.string_field("id", unit.id);
    json.string_field("name", unit.name);
    json.begin_array_field("pins");
    for (const auto& pin : unit.pins) {
      json.begin_object_element();
      json.string_field("id", pin.id);
      json.string_field("electricalType", pin.electrical_type);
      json.string_field("graphicStyle", pin.graphic_style);
      if (pin.number) json.string_field("number", *pin.number);
      if (pin.name) json.string_field("name", *pin.name);
      json.end_object();
    }
    json.end_array();
    json.end_object();
  }
  json.end_array();
  json.end_object();
}
void write_symbols_field(JsonWriter& json, std::string_view key, const std::vector<SymbolIR>& symbols) {
  json.begin_array_field(key);
  for (const auto& symbol : symbols) write_symbol(json, symbol);
  json.end_array();
}
void write_polyline(JsonWriter& json, const SchematicPolylineIR& item) {
  json.begin_object_element();
  json.string_field("id", item.id);
  json.begin_array_field("points");
  for (const auto& point : item.points) {
    json.begin_object_element();
    write_point_object(json, point);
    json.end_object();
  }
  json.end_array();
  write_stroke_field(json, item.stroke);
  if (item.uuid) json.string_field("uuid", *item.uuid);
  json.end_object();
}
void write_label_body(JsonWriter& json, const SchematicLabelIR& label) {
  json.string_field("id", label.id);
  json.string_field("text", label.text);
  write_at_field(json, "at", label.at);
  if (label.fields_autoplaced) json.bool_field("fieldsAutoplaced", *label.fields_autoplaced);
  write_effects_field(json, label.effects);
  write_properties_field(json, label.properties);
  if (label.uuid) json.string_field("uuid", *label.uuid);
}
void write_label(JsonWriter& json, const SchematicLabelIR& label) {
  json.begin_object_element();
  write_label_body(json, label);
  json.end_object();
}
void write_sheet_instances_object(JsonWriter& json, const SchematicSheetInstancesIR& instances) {
  json.begin_array_field("paths");
  for (const auto& path : instances.paths) {
    json.begin_object_element();
    json.string_field("id", path.id);
    json.string_field("path", path.path);
    if (path.page) json.string_field("page", *path.page);
    json.end_object();
  }
  json.end_array();
  json.begin_array_field("projects");
  for (const auto& project : instances.projects) {
    json.begin_object_element();
    json.string_field("name", project.name);
    json.begin_array_field("paths");
    for (const auto& path : project.paths) {
      json.begin_object_element();
      json.string_field("id", path.id);
      json.string_field("path", path.path);
      if (path.page) json.string_field("page", *path.page);
      json.end_object();
    }
    json.end_array();
    json.end_object();
  }
  json.end_array();
}
void write_sheet_instances_field(JsonWriter& json, const SchematicSheetInstancesIR& instances) {
  json.begin_object_field("sheetInstances");
  write_sheet_instances_object(json, instances);
  json.end_object();
}
void write_schematic_symbol(JsonWriter& json, const SchematicSymbolInstanceIR& symbol) {
  json.begin_object_element();
  json.string_field("id", symbol.id);
  json.string_field("libId", symbol.lib_id);
  write_at_field(json, "at", symbol.at);
  if (symbol.unit) json.number_field("unit", *symbol.unit);
  if (symbol.body_style) json.number_field("bodyStyle", *symbol.body_style);
  if (symbol.uuid) json.string_field("uuid", *symbol.uuid);
  write_properties_field(json, symbol.properties);
  json.begin_array_field("pins");
  for (const auto& pin : symbol.pins) {
    json.begin_object_element();
    json.string_field("number", pin.number);
    if (pin.uuid) json.string_field("uuid", *pin.uuid);
    json.end_object();
  }
  json.end_array();
  if (symbol.instances) {
    json.begin_object_field("instances");
    json.begin_array_field("projects");
    for (const auto& project : symbol.instances->projects) {
      json.begin_object_element();
      json.string_field("name", project.name);
      json.begin_array_field("paths");
      for (const auto& path : project.paths) {
        json.begin_object_element();
        json.string_field("path", path.path);
        if (path.reference) json.string_field("reference", *path.reference);
        if (path.unit) json.number_field("unit", *path.unit);
        json.end_object();
      }
      json.end_array();
      json.end_object();
    }
    json.end_array();
    json.end_object();
  }
  json.end_object();
}
}  // namespace

std::string serialize_schematic_ir_json(const SchematicIR& schematic, int space, bool trailing_newline) {
  JsonWriter json(space);
  json.begin_object();
  if (schematic.version) json.number_field("version", *schematic.version);
  if (schematic.generator) json.string_field("generator", *schematic.generator);
  if (schematic.generator_version) json.string_field("generatorVersion", *schematic.generator_version);
  if (schematic.uuid) json.string_field("uuid", *schematic.uuid);
  if (schematic.paper) json.string_field("paper", *schematic.paper);
  if (schematic.embedded_fonts) json.bool_field("embeddedFonts", *schematic.embedded_fonts);
  write_symbols_field(json, "libSymbols", schematic.lib_symbols);
  json.begin_array_field("symbols"); for (const auto& symbol : schematic.symbols) write_schematic_symbol(json, symbol); json.end_array();
  json.begin_array_field("wires"); for (const auto& wire : schematic.wires) write_polyline(json, wire); json.end_array();
  json.begin_array_field("buses"); for (const auto& bus : schematic.buses) write_polyline(json, bus); json.end_array();
  json.begin_array_field("busEntries");
  for (const auto& entry : schematic.bus_entries) {
    json.begin_object_element(); json.string_field("id", entry.id); write_at_field(json, "at", entry.at);
    write_point_field(json, "size", entry.size); write_stroke_field(json, entry.stroke);
    if (entry.uuid) json.string_field("uuid", *entry.uuid); json.end_object();
  }
  json.end_array();
  json.begin_array_field("junctions");
  for (const auto& junction : schematic.junctions) {
    json.begin_object_element(); json.string_field("id", junction.id); write_at_field(json, "at", junction.at);
    if (junction.diameter) json.number_field("diameter", *junction.diameter); write_color_field(json, junction.color);
    if (junction.uuid) json.string_field("uuid", *junction.uuid); json.end_object();
  }
  json.end_array();
  json.begin_array_field("noConnects"); for (const auto& item : schematic.no_connects) {
    json.begin_object_element(); json.string_field("id", item.id); write_at_field(json, "at", item.at);
    if (item.uuid) json.string_field("uuid", *item.uuid); json.end_object();
  } json.end_array();
  json.begin_array_field("labels"); for (const auto& label : schematic.labels) write_label(json, label); json.end_array();
  json.begin_array_field("globalLabels"); for (const auto& label : schematic.global_labels) {
    json.begin_object_element(); write_label_body(json, label); if (label.shape) json.string_field("shape", *label.shape); json.end_object();
  } json.end_array();
  json.begin_array_field("hierarchicalLabels"); for (const auto& label : schematic.hierarchical_labels) {
    json.begin_object_element(); write_label_body(json, label); if (label.shape) json.string_field("shape", *label.shape); json.end_object();
  } json.end_array();
  json.begin_array_field("sheets");
  for (const auto& sheet : schematic.sheets) {
    json.begin_object_element(); json.string_field("id", sheet.id); write_at_field(json, "at", sheet.at);
    write_point_field(json, "size", sheet.size); if (sheet.fields_autoplaced) json.bool_field("fieldsAutoplaced", *sheet.fields_autoplaced);
    write_stroke_field(json, sheet.stroke); write_fill_field(json, sheet.fill); write_properties_field(json, sheet.properties);
    json.begin_array_field("pins");
    for (const auto& pin : sheet.pins) {
      json.begin_object_element(); json.string_field("id", pin.id); json.string_field("name", pin.name);
      json.string_field("electricalType", pin.electrical_type); write_at_field(json, "at", pin.at);
      write_effects_field(json, pin.effects); if (pin.uuid) json.string_field("uuid", *pin.uuid); json.end_object();
    }
    json.end_array();
    if (sheet.instances) { json.begin_object_field("instances"); write_sheet_instances_object(json, *sheet.instances); json.end_object(); }
    if (sheet.uuid) json.string_field("uuid", *sheet.uuid); json.end_object();
  }
  json.end_array();
  write_sheet_instances_field(json, schematic.sheet_instances);
  json.end_object();
  json.finish_newline(trailing_newline);
  return json.str();
}

}  // namespace kicad_interop
