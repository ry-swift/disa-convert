#include "disa_converter/disa.hpp"
#include "disa_symbol_common.hpp"
#include "disa_symbol_defaults.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
namespace disa_converter {
using detail::apply_required_symbol_properties;
namespace {
std::string encode_id_component(std::string value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '/')
      out += "%2F";
    else
      out.push_back(ch);
  }
  return out;
}
std::string trim_lower_ascii(std::string_view value) {
  std::size_t first = 0;
  while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
  std::size_t last = value.size();
  while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1U]))) --last;
  return detail::lower_ascii(std::string(value.substr(first, last - first)));
}
bool is_no_connect_pin_name(std::string_view name) {
  const auto value = trim_lower_ascii(name);
  return value == "nc" || value == "no_connect" || value == "no connect";
}
bool equals_ascii_ci(std::string_view left, std::string_view right) { return trim_lower_ascii(left) == trim_lower_ascii(right); }
std::string gsym_fill_type(std::string_view disa_fill_style) {
  if (equals_ascii_ci(disa_fill_style, "None")) return "none";
  return equals_ascii_ci(disa_fill_style, "Solid") ? "outline" : detail::lower_ascii(std::string(disa_fill_style));
}
std::string gsym_electrical_type(std::string_view disa, std::string_view pin_name) {
  if (disa == "Input") return "input";
  if (disa == "Output") return "output";
  if (disa == "Bidirectional") return "bidirectional";
  if (disa == "ThreeState") return "tri_state";
  if (disa == "Passive") return "passive";
  if (disa == "OpenCollector") return "open_collector";
  if (disa == "OpenEmitter") return "open_emitter";
  if (disa == "Power") return "power_in";
  if (disa == "Undefined" && is_no_connect_pin_name(pin_name)) return "no_connect";
  return "unspecified";
}
std::string gsym_pin_graphic_style(std::string_view shape) { return equals_ascii_ci(shape, "Dot") ? "inverted" : "line"; }
template <typename Record>
std::unordered_map<std::string, const Record*> by_id(const std::vector<Record>& records) {
  std::unordered_map<std::string, const Record*> result;
  for (const auto& record : records) {
    if (!record.id.empty()) result.emplace(record.id, &record);
  }
  return result;
}
struct DisaSymbolMaps {
  std::unordered_map<std::string, const DisaPinRecord*> pins; std::unordered_map<std::string, const DisaSymbolAttributeRecord*> attributes;
  std::unordered_map<std::string, const DisaFontDefinitionRecord*> fonts; std::unordered_map<std::string, const DisaSymbolTextRecord*> texts;
  std::unordered_map<std::string, const DisaSymbolTextShapeRecord*> symbol_texts; std::unordered_map<std::string, const DisaSymbolShapeRecord*> symbol_shapes;
  std::unordered_map<std::string, const DisaSymbolLineSegmentRecord*> line_segments; std::unordered_map<std::string, const DisaSymbolPolycurveRecord*> polycurves;
  std::unordered_map<std::string, const DisaSymbolCircleRecord*> circles;
  std::unordered_map<std::string, const DisaSymbolEllipseRecord*> ellipses;
  std::unordered_map<std::string, const DisaSymbolArcRecord*> arcs;
  std::unordered_map<std::string, const DisaSymbolRectangleRecord*> rectangles;
};
DisaSymbolMaps maps_for_package(const DisaSymbolPackage& package) {
  return {.pins = by_id(package.pins),
          .attributes = by_id(package.attributes), .fonts = by_id(package.font_definitions),
          .texts = by_id(package.texts), .symbol_texts = by_id(package.symbol_texts),
          .symbol_shapes = by_id(package.symbol_shapes),
          .line_segments = by_id(package.line_segments), .polycurves = by_id(package.polycurves),
          .circles = by_id(package.circles), .ellipses = by_id(package.ellipses),
          .arcs = by_id(package.arcs), .rectangles = by_id(package.rectangles)};
}
Point2D arc_point(const DisaSymbolArcRecord& arc, double angle) {
  return {.x = arc.center.x + arc.radius * std::cos(angle), .y = arc.center.y + arc.radius * std::sin(angle)};
}
SymbolGraphic arc_graphic(const DisaSymbolArcRecord& arc) {
  SymbolGraphic graphic;
  graphic.kind = "arc";
  graphic.start = arc_point(arc, arc.start_angle);
  graphic.mid = arc_point(arc, arc.start_angle + (arc.end_angle - arc.start_angle) / 2.0);
  graphic.end = arc_point(arc, arc.end_angle);
  return graphic;
}
void apply_shape_style(SymbolGraphic& graphic, const DisaSymbolShapeRecord& source) {
  if (source.line_width || source.line_style || source.line_visible) {
    StrokeStyle stroke;
    stroke.width = source.line_visible == false ? std::optional<double>(0.0) : source.line_width;
    if (source.line_style) stroke.type = detail::lower_ascii(*source.line_style);
    if (source.line_visible) stroke.visible = *source.line_visible;
    graphic.stroke = std::move(stroke);
  }
  if (source.fill_style) {
    FillStyle fill;
    fill.type = gsym_fill_type(*source.fill_style);
    graphic.fill = std::move(fill);
  }
}
std::optional<SymbolGraphic> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
                                                          const DisaSymbolMaps& maps,
                                                          std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  auto push_missing = [&](std::string ref) {
    if (diagnostics) {
      diagnostics->push_back(detail::disa_blocking(
          "MISSING_OBJECT_REFERENCE", "DISA SymbolShape references a missing geometry object: " + ref, path));
    }
  };
  auto push_unsupported = [&](std::string message) {
    if (diagnostics)
      diagnostics->push_back(detail::disa_blocking("UNSUPPORTED_SYMBOL_SHAPE", std::move(message), path));
  };
  SymbolGraphic graphic;
  if (const auto found = maps.rectangles.find(source.shape); found != maps.rectangles.end()) {
    const auto& rectangle = *found->second;
    if (std::abs(rectangle.rotation) > 1e-9) {
      push_unsupported("Rotated DISA Rectangle is not supported by GSYM rectangle export.");
      return std::nullopt;
    }
    graphic.kind = "rectangle";
    graphic.start = Point2D{.x = rectangle.position.x, .y = rectangle.position.y - rectangle.height};
    graphic.end = Point2D{.x = rectangle.position.x + rectangle.width, .y = rectangle.position.y};
  } else if (const auto found = maps.circles.find(source.shape); found != maps.circles.end()) {
    graphic.kind = "circle";
    graphic.center = found->second->center;
    graphic.radius = found->second->radius;
  } else if (const auto found = maps.ellipses.find(source.shape); found != maps.ellipses.end()) {
    if (std::abs(found->second->radius_x - found->second->radius_y) > 1e-9) {
      if (diagnostics) diagnostics->push_back(detail::disa_blocking("UNSUPPORTED_SYMBOL_ELLIPSE",
          "GSYM cannot represent a non-circular DISA Ellipse2D without loss.", path));
      return std::nullopt;
    }
    graphic.kind = "circle"; graphic.center = found->second->center; graphic.radius = found->second->radius_x;
  } else if (const auto found = maps.line_segments.find(source.shape); found != maps.line_segments.end()) {
    graphic.kind = "polyline";
    graphic.points = {found->second->start, found->second->end};
  } else if (const auto found = maps.arcs.find(source.shape); found != maps.arcs.end()) {
    graphic = arc_graphic(*found->second);
  } else if (const auto found = maps.polycurves.find(source.shape); found != maps.polycurves.end()) {
    std::vector<const DisaSymbolLineSegmentRecord*> lines;
    std::vector<const DisaSymbolArcRecord*> arcs;
    for (const auto& curve_ref : found->second->curves) {
      if (const auto line = maps.line_segments.find(curve_ref); line != maps.line_segments.end()) {
        lines.push_back(line->second);
      } else if (const auto arc = maps.arcs.find(curve_ref); arc != maps.arcs.end()) {
        arcs.push_back(arc->second);
      } else {
        push_missing(curve_ref);
        return std::nullopt;
      }
    }
    if (!lines.empty() && arcs.empty()) {
      graphic.kind = "polyline";
      graphic.points.push_back(lines.front()->start);
      for (const auto* line : lines) {
        if (graphic.points.back().x != line->start.x || graphic.points.back().y != line->start.y) {
          graphic.points.push_back(line->start);
        }
        graphic.points.push_back(line->end);
      }
    } else if (lines.empty() && arcs.size() == 1U) {
      graphic = arc_graphic(*arcs.front());
    } else {
      push_unsupported("DISA Polycurve with mixed or multiple arc segments is not supported.");
      return std::nullopt;
    }
  } else {
    push_missing(source.shape);
    return std::nullopt;
  }
  apply_shape_style(graphic, source);
  return graphic;
}
std::optional<TextEffects> effects_from_text(const DisaSymbolTextRecord* text, const DisaSymbolMaps& maps) {
  if (text == nullptr) return std::nullopt;
  TextEffects effects;
  TextEffects::Font font;
  if (text->font_size) {
    const double size = *text->font_size;
    font.size = Point2D{.x = size, .y = size};
  }
  if (const auto found = maps.fonts.find(text->font_definition); found != maps.fonts.end()) {
    if (!found->second->font_family.empty() && !equals_ascii_ci(found->second->font_family, "Arial")) {
      font.face = found->second->font_family;
    }
    if (found->second->italic == true) font.italic = true;
    if (found->second->weight && *found->second->weight > 400.0) font.bold = true;
  }
  if (font.size || font.bold || font.italic || font.face) effects.font = std::move(font);
  return effects.font ? std::optional<TextEffects>(std::move(effects)) : std::nullopt;
}
std::optional<Placement2D> at_from_text(const DisaSymbolTextRecord* text) {
  if (text == nullptr) return std::nullopt;
  return Placement2D{.x = text->origin.x, .y = text->origin.y, .rotation = text->rotation * 180.0 / detail::kDisaPi};
}
std::optional<SymbolGraphic> graphic_from_text_record(const DisaSymbolTextRecord* text, const DisaSymbolMaps& maps) {
  if (text == nullptr) return std::nullopt;
  SymbolGraphic graphic;
  graphic.kind = "text";
  graphic.value = text->text;
  graphic.at = at_from_text(text);
  graphic.effects = effects_from_text(text, maps);
  return graphic;
}
std::optional<SymbolGraphic> graphic_from_symbol_text(const DisaSymbolTextShapeRecord& source,
                                                         const DisaSymbolMaps& maps,
                                                         std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  const auto found = maps.texts.find(source.text);
  if (found == maps.texts.end()) {
    if (diagnostics) {
      diagnostics->push_back(detail::disa_blocking(
          "MISSING_OBJECT_REFERENCE", "DISA SymbolText references a missing Text2D: " + source.text, std::move(path)));
    }
    return std::nullopt;
  }
  return graphic_from_text_record(found->second, maps);
}
PropertyIR property_from_attribute(const std::string& symbol_id, const DisaSymbolAttributeRecord& attribute,
                                   const DisaSymbolMaps& maps) {
  const auto* text = attribute.text.empty() ? nullptr : maps.texts.at(attribute.text);
  PropertyIR property;
  property.id = symbol_id + "/property:" + encode_id_component(attribute.id.empty() ? attribute.key : attribute.id);
  property.key = attribute.key;
  property.value = attribute.value;
  property.at = at_from_text(text);
  if (!attribute.value_visible) property.hidden = true;
  property.effects = effects_from_text(text, maps);
  return property;
}
PinIR pin_from_record(const std::string& unit_id, const DisaPinRecord& source_pin, const DisaSymbolMaps& maps) {
  PinIR pin;
  pin.id = unit_id + "/pin:" + encode_id_component(source_pin.id);
  pin.electrical_type = gsym_electrical_type(source_pin.electrical_type, source_pin.name);
  pin.graphic_style = gsym_pin_graphic_style(source_pin.pin_shape);
  pin.at = source_pin.at;
  pin.length = source_pin.length;
  if (!source_pin.visible) pin.hidden = true;
  pin.name = source_pin.name;
  pin.number = source_pin.number;
  if (const auto attribute = maps.attributes.find(source_pin.name_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.name_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps);
    pin.name_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
  }
  if (const auto attribute = maps.attributes.find(source_pin.number_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.number_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps);
    pin.number_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
  }
  return pin;
}
bool is_bare_disa_subpart_name(std::string_view name) {
  return name.empty() || name == "1";
}
bool is_explicit_unit_name(std::string_view symbol_name, std::string_view subpart_name) {
  const std::string prefix = std::string(symbol_name) + "_";
  return subpart_name.rfind(prefix, 0) == 0;
}
std::string common_unit_name(const SymbolIR& symbol) {
  return symbol.name + "_0_1";
}
std::string pin_unit_name(const SymbolIR& symbol) {
  return symbol.name + "_1_1";
}
SymbolUnitIR make_unit(const SymbolIR& symbol, std::string name) {
  SymbolUnitIR unit;
  unit.name = std::move(name);
  unit.id = symbol.id + "/unit:" + encode_id_component(unit.name);
  return unit;
}
void append_non_pin_shape(SymbolUnitIR& unit, const std::string& shape_ref, const DisaSymbolMaps& maps) {
  if (const auto shape = maps.symbol_shapes.find(shape_ref); shape != maps.symbol_shapes.end()) {
    if (const auto graphic_ast = graphic_from_symbol_shape(*shape->second, maps, nullptr, {})) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .graphic = *graphic_ast});
    }
  } else if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
    if (const auto graphic_ast = graphic_from_symbol_text(*text->second, maps, nullptr, {})) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .graphic = *graphic_ast});
    }
  } else if (const auto text = maps.texts.find(shape_ref); text != maps.texts.end()) {
    if (const auto graphic_ast = graphic_from_text_record(text->second, maps)) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .graphic = *graphic_ast});
    }
  }
}
void append_explicit_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps) {
  auto unit = make_unit(symbol, source_subpart.name.empty() ? common_unit_name(symbol) : source_subpart.name);
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      unit.pins.push_back(pin_from_record(unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(unit, shape_ref, maps);
  }
  symbol.units.push_back(std::move(unit));
}
void append_synthesized_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps) {
  auto graphics_unit = make_unit(symbol, common_unit_name(symbol));
  auto pins_unit = make_unit(symbol, pin_unit_name(symbol));
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      pins_unit.pins.push_back(pin_from_record(pins_unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(graphics_unit, shape_ref, maps);
  }
  if (!graphics_unit.graphics.empty() || pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(graphics_unit));
  }
  if (!pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(pins_unit));
  }
}
}  // namespace
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(),
                     [](const auto& diagnostic) { return diagnostic.severity == "blocking"; });
}
void validate_disa_symbol_package(DisaSymbolPackage& package) {
  const auto maps = maps_for_package(package);
  for (std::size_t index = 0; index < package.attributes.size(); ++index) {
    const auto& attribute = package.attributes[index];
    if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) {
      package.diagnostics.push_back(detail::disa_blocking(
          "MISSING_OBJECT_REFERENCE", "DISA SymbolAttribute references a missing Text2D: " + attribute.text,
          "$.SymbolAttribute[" + std::to_string(index) + "].Text"));
    }
  }
  for (std::size_t symbol_index = 0; symbol_index < package.symbols.size(); ++symbol_index) {
    const auto& symbol = package.symbols[symbol_index];
    for (std::size_t subpart_index = 0; subpart_index < symbol.subparts.size(); ++subpart_index) {
      const auto& subpart = symbol.subparts[subpart_index];
      for (std::size_t shape_index = 0; shape_index < subpart.shapes.size(); ++shape_index) {
        const auto& shape_ref = subpart.shapes[shape_index];
        if (maps.pins.find(shape_ref) != maps.pins.end() || maps.attributes.find(shape_ref) != maps.attributes.end()) continue;
        const auto path = "$.Symbol[" + std::to_string(symbol_index) + "].SubPart[" + std::to_string(subpart_index) +
                          "].Shapes[" + std::to_string(shape_index) + "]";
        if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
          (void)graphic_from_symbol_text(*text->second, maps, &package.diagnostics, path);
          continue;
        }
        if (maps.texts.find(shape_ref) != maps.texts.end()) continue;
        const auto shape = maps.symbol_shapes.find(shape_ref);
        if (shape == maps.symbol_shapes.end()) {
          package.diagnostics.push_back(detail::disa_blocking(
              "MISSING_OBJECT_REFERENCE",
              "DISA SubPart references a missing Pin, SymbolShape or SymbolText: " + shape_ref, path));
          continue;
        }
        (void)graphic_from_symbol_shape(*shape->second, maps, &package.diagnostics, path);
      }
    }
  }
}
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package) {
  SymbolLibraryIR library;
  const auto maps = maps_for_package(package);
  for (const auto& source_symbol : package.symbols) {
    SymbolIR symbol;
    symbol.id = "disa:symbol:" + encode_id_component(source_symbol.id);
    symbol.name = source_symbol.name.empty() ? source_symbol.id : source_symbol.name;
    symbol.pin_names = PinDisplayOptions{.offset = 1.016};
    for (const auto& attribute : package.attributes) {
      if (attribute.key == "Pin Name" || attribute.key == "Pin Number") continue;
      if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) continue;
      symbol.properties.push_back(property_from_attribute(symbol.id, attribute, maps));
    }
    std::vector<DisaSubPartRecord> subparts = source_symbol.subparts;
    if (subparts.empty()) {
      DisaSubPartRecord fallback{.name = "1"};
      for (const auto& shape : package.symbol_shapes) fallback.shapes.push_back(shape.id);
      for (const auto& text : package.symbol_texts) fallback.shapes.push_back(text.id);
      for (const auto& pin : package.pins) fallback.shapes.push_back(pin.id);
      subparts.push_back(std::move(fallback));
    }
    for (const auto& source_subpart : subparts) {
      if (!is_bare_disa_subpart_name(source_subpart.name) &&
          is_explicit_unit_name(symbol.name, source_subpart.name)) {
        append_explicit_subpart(symbol, source_subpart, maps);
      } else {
        append_synthesized_subpart(symbol, source_subpart, maps);
      }
    }
    apply_required_symbol_properties(symbol);
    library.symbols.push_back(std::move(symbol));
  }
  return library;
}
}  // namespace disa_converter
