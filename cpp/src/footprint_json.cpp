#include "ir_json_writer.hpp"

#include "kicad_interop/footprint.hpp"

namespace kicad_interop {
namespace {

// Footprint IR JSON 是内部可验证投影，不声明为 DFOO 或 KiCad 的无损 JSON。字段顺序手写固定，便于
// PC 侧日志、回归测试和人工 diff 稳定定位 pad、图形和属性数量变化。
using detail::JsonWriter;
using detail::write_at_object;
using detail::write_point_object;

void write_pad(JsonWriter& json, const FootprintPadIR& pad) {
  json.begin_object_element();
  json.string_field("id", pad.id);
  if (pad.source_stamp) json.string_field("sourceStamp", *pad.source_stamp);
  json.string_field("number", pad.number);
  if (!pad.pad_stack.empty()) json.string_field("padStack", pad.pad_stack);
  json.string_field("type", pad.type);
  json.string_field("shape", pad.shape);
  if (pad.drill_diameter) json.number_field("drillDiameter", *pad.drill_diameter);
  json.begin_object_field("at");
  write_at_object(json, pad.at);
  json.end_object();
  json.begin_object_field("size");
  write_point_object(json, pad.size);
  json.end_object();
  json.begin_array_field("layers");
  for (const auto& layer : pad.layers) json.string_element(layer);
  json.end_array();
  json.end_object();
}

void write_pad_stack(JsonWriter& json, const FootprintPadStackIR& stack) {
  json.begin_object_element();
  json.string_field("id", stack.id);
  json.string_field("name", stack.name);
  json.string_field("type", stack.type);
  json.string_field("shape", stack.shape);
  if (stack.drill_diameter) json.number_field("drillDiameter", *stack.drill_diameter);
  json.begin_object_field("size");
  write_point_object(json, stack.size);
  json.end_object();
  json.begin_array_field("layers");
  for (const auto& layer : stack.layers) json.string_element(layer);
  json.end_array();
  json.end_object();
}

void write_line(JsonWriter& json, const FootprintLineIR& line) {
  json.begin_object_element();
  json.string_field("id", line.id);
  if (line.source_stamp) json.string_field("sourceStamp", *line.source_stamp);
  json.string_field("layer", line.layer);
  json.number_field("width", line.width);
  json.begin_object_field("start");
  write_point_object(json, line.start);
  json.end_object();
  json.begin_object_field("end");
  write_point_object(json, line.end);
  json.end_object();
  json.end_object();
}

void write_attribute(JsonWriter& json, const FootprintAttributeIR& attribute) {
  json.begin_object_element();
  json.string_field("id", attribute.id);
  json.string_field("key", attribute.key);
  json.string_field("value", attribute.value);
  json.string_field("layer", attribute.layer);
  json.bool_field("valueVisible", attribute.value_visible);
  json.end_object();
}

void write_property(JsonWriter& json, const FootprintPropertyIR& property) {
  json.begin_object_element();
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  json.end_object();
}

}  // namespace

std::string serialize_footprint_ir_json(const FootprintPackageIR& package, int space, bool trailing_newline) {
  JsonWriter json(space);
  json.begin_object();
  json.begin_array_field("footprints");
  for (const auto& footprint : package.footprints) {
    json.begin_object_element();
    json.string_field("id", footprint.id);
    json.string_field("name", footprint.name);
    json.string_field("reference", footprint.reference);
    json.string_field("value", footprint.value);
    json.begin_array_field("padStacks");
    for (const auto& stack : footprint.pad_stacks) write_pad_stack(json, stack);
    json.end_array();
    json.begin_array_field("pads");
    for (const auto& pad : footprint.pads) write_pad(json, pad);
    json.end_array();
    json.begin_array_field("lines");
    for (const auto& line : footprint.lines) write_line(json, line);
    json.end_array();
    json.begin_array_field("attributes");
    for (const auto& attribute : footprint.attributes) write_attribute(json, attribute);
    json.end_array();
    json.begin_array_field("properties");
    for (const auto& property : footprint.properties) write_property(json, property);
    json.end_array();
    json.end_object();
  }
  json.end_array();
  json.end_object();
  json.finish_newline(trailing_newline);
  return json.str();
}

}  // namespace kicad_interop
