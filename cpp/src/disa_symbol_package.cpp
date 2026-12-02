#include "disa_converter/disa.hpp"
#include "disa_parse_internal.hpp"
#include "disa_symbol_common.hpp"
#include "disa_symbol_defaults.hpp"
#include "disa_symbol_geometry.hpp"
#include "disa_text_effects.hpp"
#include "disa_symbol_attachment.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <cmath>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
namespace disa_converter {
using detail::apply_required_symbol_properties;
using detail::DisaSymbolMaps;
using detail::graphic_from_symbol_shape;
namespace {
struct GraphicProjection {
  std::vector<std::optional<SymbolGraphic>> values;
  std::size_t next = 0;
};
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
std::string gsym_electrical_type(std::string_view disa) {
  if (disa == "Input") return "input";
  if (disa == "Output") return "output";
  if (disa == "Bidirectional") return "bidirectional";
  if (disa == "ThreeState") return "tri_state";
  if (disa == "Passive") return "passive";
  if (disa == "OpenCollector") return "open_collector";
  if (disa == "OpenEmitter") return "open_emitter";
  if (disa == "Power" || disa == "Ground") return "power_in";
  return "unspecified";
}
std::string gsym_pin_graphic_style(std::string_view shape) {
  if (shape == "Dot") return "inverted";
  if (shape == "Clock") return "clock";
  if (shape == "DotClock") return "inverted_clock";
  if (shape == "ClockLow") return "clock_low";
  if (shape == "InputLow") return "input_low";
  if (shape == "OutputLow") return "output_low";
  if (shape == "FallingEdgeClock") return "edge_clock_high";
  return "line";
}
template <typename Record>
std::unordered_map<std::string, const Record*> by_id(const std::vector<Record>& records) {
  std::unordered_map<std::string, const Record*> result;
  for (const auto& record : records) {
    if (!record.id.empty()) result.emplace(record.id, &record);
  }
  return result;
}
DisaSymbolMaps maps_for_package(const DisaSymbolPackage& package, std::size_t max_curve_segments) {
  return {by_id(package.pins),
          by_id(package.attributes), by_id(package.font_definitions),
          by_id(package.texts), by_id(package.symbol_texts),
          by_id(package.symbol_shapes), by_id(package.attachments),
          by_id(package.line_segments), by_id(package.polycurves),
          by_id(package.circles), by_id(package.ellipses),
          by_id(package.arcs), by_id(package.rectangles), by_id(package.beziers),
          by_id(package.elliptic_arcs), by_id(package.ngons), max_curve_segments};
}
std::optional<TextEffects> effects_from_text(const DisaSymbolTextRecord* text, const DisaSymbolMaps& maps,
                                            bool pin_label = false) {
  if (text == nullptr) return std::nullopt;
  if (text->glyphs) {
    if (!pin_label) return TextEffects{{}, {}, {}, text->glyphs};
    // 引脚标签归属原生 name/number，不把已排版字形再绘成独立图形。
    return detail::project_disa_text_effects(text->font_size, nullptr, text->font_size == 0.0);
  }
  const auto found = maps.fonts.find(text->font_definition);
  return detail::project_disa_text_effects(text->font_size, found == maps.fonts.end() ? nullptr : found->second,
                                          text->font_size == 0.0);
}
void apply_text_color(std::optional<TextEffects>& effects, const std::vector<double>& color) {
  if (color.empty()) return;
  if (!effects) effects = TextEffects{};
  if (!effects->font) effects->font = TextEffects::Font{};
  // 颜色属于使用 Text2D 的角色，不能改写可能被其它角色复用的基础文本。
  effects->font->color = color;
}
std::optional<Placement2D> at_from_text(const DisaSymbolTextRecord* text) {
  if (text == nullptr) return std::nullopt;
  return Placement2D{text->origin.x, text->origin.y, text->rotation * 180.0 / detail::kDisaPi};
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
  auto graphic = graphic_from_text_record(found->second, maps);
  if (graphic) apply_text_color(graphic->effects, source.fill_color);
  return graphic;
}
PropertyIR property_from_attribute(const std::string& symbol_id, const DisaSymbolAttributeRecord& attribute,
                                   const DisaSymbolMaps& maps) {
  const auto* text = attribute.text.empty() ? nullptr : maps.texts.at(attribute.text);
  PropertyIR property;
  property.id = symbol_id + "/property:" + encode_id_component(attribute.id.empty() ? attribute.key : attribute.id);
  property.source_id = attribute.id;
  property.key = attribute.key;
  property.value = attribute.value;
  property.at = at_from_text(text);
  if (!attribute.value_visible) property.hidden = true;
  property.effects = effects_from_text(text, maps);
  apply_text_color(property.effects, attribute.fill_color);
  return property;
}
PinIR pin_from_record(const std::string& unit_id, const DisaPinRecord& source_pin, const DisaSymbolMaps& maps) {
  PinIR pin;
  pin.id = unit_id + "/pin:" + encode_id_component(source_pin.id);
  pin.source_id = source_pin.id;
  pin.name_source_id = source_pin.name_attribute_id;
  pin.number_source_id = source_pin.number_attribute_id;
  pin.electrical_type = gsym_electrical_type(source_pin.electrical_type);
  pin.graphic_style = gsym_pin_graphic_style(source_pin.pin_shape);
  pin.at = source_pin.at;
  pin.length = source_pin.length;
  if (!source_pin.visible) pin.hidden = true;
  pin.name = detail::project_disa_pin_name(source_pin.name);
  pin.number = source_pin.number;
  if (const auto attribute = maps.attributes.find(source_pin.name_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.name_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps, true);
    apply_text_color(pin.name_effects, attribute->second->fill_color);
    pin.name_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
    if (!attribute->second->value_visible) {
      if (!pin.name_effects) pin.name_effects = TextEffects{};
      pin.name_effects->hidden = true;
    }
  }
  if (const auto attribute = maps.attributes.find(source_pin.number_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.number_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps, true);
    apply_text_color(pin.number_effects, attribute->second->fill_color);
    pin.number_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
    if (!attribute->second->value_visible) {
      if (!pin.number_effects) pin.number_effects = TextEffects{};
      pin.number_effects->hidden = true;
    }
  }
  for (const auto& reference : source_pin.attributes)
    pin.attributes.push_back(property_from_attribute(unit_id, *maps.attributes.at(reference), maps));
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
void append_non_pin_shape(SymbolUnitIR& unit, const std::string& shape_ref, const DisaSymbolMaps& maps,
                          GraphicProjection* projection) {
  std::optional<SymbolGraphic> graphic;
  if (projection) {
    if (maps.attributes.find(shape_ref) != maps.attributes.end()) return;
    graphic = std::move(projection->values.at(projection->next++));
  } else if (const auto shape = maps.symbol_shapes.find(shape_ref); shape != maps.symbol_shapes.end()) {
    graphic = graphic_from_symbol_shape(*shape->second, maps, nullptr, {}, maps.max_curve_segments);
  } else if (const auto attachment = maps.attachments.find(shape_ref); attachment != maps.attachments.end()) {
    graphic = detail::graphic_from_symbol_attachment(*attachment->second, maps, nullptr, {}, maps.max_curve_segments);
  } else if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
    graphic = graphic_from_symbol_text(*text->second, maps, nullptr, {});
  } else if (const auto text = maps.texts.find(shape_ref); text != maps.texts.end()) {
    graphic = graphic_from_text_record(text->second, maps);
  }
  if (graphic) unit.graphics.push_back({unit.id + "/graphic:" + encode_id_component(shape_ref),
      graphic->kind, std::move(*graphic), shape_ref,
      maps.symbol_shapes.find(shape_ref) != maps.symbol_shapes.end() ? "SymbolShape" :
                     maps.attachments.find(shape_ref) != maps.attachments.end() ? "SymbolAttachment" :
                     maps.symbol_texts.find(shape_ref) != maps.symbol_texts.end() ? "SymbolText" : "Text2D"});
}
void append_explicit_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps,
                             const std::string& target_name, GraphicProjection* projection) {
  auto unit = make_unit(symbol, target_name);
  unit.source_name = source_subpart.name;
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      unit.pins.push_back(pin_from_record(unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(unit, shape_ref, maps, projection);
  }
  symbol.units.push_back(std::move(unit));
}
void append_synthesized_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps,
                                GraphicProjection* projection) {
  auto graphics_unit = make_unit(symbol, common_unit_name(symbol));
  auto pins_unit = make_unit(symbol, pin_unit_name(symbol));
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      pins_unit.pins.push_back(pin_from_record(pins_unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(graphics_unit, shape_ref, maps, projection);
  }
  if (!graphics_unit.graphics.empty() || pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(graphics_unit));
  }
  if (!pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(pins_unit));
  }
}
// 校验和投影必须使用相同的缺省子部件，避免无 SubPart 时跳过错误诊断而丢图形。
std::vector<DisaSubPartRecord> symbol_subparts(const DisaSymbolRecord& symbol, const DisaSymbolPackage& package) {
  if (!symbol.subparts.empty()) return symbol.subparts;
  DisaSubPartRecord fallback{};
  for (const auto& shape : package.symbol_shapes) fallback.shapes.push_back(shape.id);
  for (const auto& text : package.symbol_texts) fallback.shapes.push_back(text.id);
  for (const auto& pin : package.pins) fallback.shapes.push_back(pin.id);
  for (const auto& attribute : package.attributes) fallback.shapes.push_back(attribute.id);
  for (const auto& attachment : package.attachments) fallback.shapes.push_back(attachment.id);
  return {std::move(fallback)};
}
}  // namespace
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(),
                     [](const auto& diagnostic) { return diagnostic.severity == "blocking"; });
}
namespace {
void validate_package(DisaSymbolPackage& package, const DisaSymbolMaps& maps, GraphicProjection* projection) {
  detail::validate_symbol_fidelity(package, maps);
  for (std::size_t index = 0; index < package.attributes.size(); ++index) {
    const auto& attribute = package.attributes[index];
    if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) {
      package.diagnostics.push_back(detail::disa_blocking(
          "MISSING_OBJECT_REFERENCE", "DISA SymbolAttribute references a missing Text2D: " + attribute.text,
          "$.SymbolAttribute[" + std::to_string(index) + "].Text"));
    }
  }
  // 已有源/样式诊断时不再进入可能抛错的投影，否则会丢失已定位的结构化诊断。
  if (has_blocking_disa_diagnostic(package)) return;
  for (std::size_t symbol_index = 0; symbol_index < package.symbols.size(); ++symbol_index) {
    const auto& symbol = package.symbols[symbol_index];
    const auto subparts = symbol_subparts(symbol, package);
    for (std::size_t subpart_index = 0; subpart_index < subparts.size(); ++subpart_index) {
      const auto& subpart = subparts[subpart_index];
      for (std::size_t shape_index = 0; shape_index < subpart.shapes.size(); ++shape_index) {
        const auto& shape_ref = subpart.shapes[shape_index];
        if (maps.pins.find(shape_ref) != maps.pins.end() || maps.attributes.find(shape_ref) != maps.attributes.end()) continue;
        const auto path = "$.Symbol[" + std::to_string(symbol_index) + "].SubPart[" + std::to_string(subpart_index) +
                          "].Shapes[" + std::to_string(shape_index) + "]";
        std::optional<SymbolGraphic> graphic;
        if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
          graphic = graphic_from_symbol_text(*text->second, maps, &package.diagnostics, path);
        } else if (const auto attachment = maps.attachments.find(shape_ref); attachment != maps.attachments.end()) {
          graphic = detail::graphic_from_symbol_attachment(*attachment->second, maps, &package.diagnostics, path,
                                                           maps.max_curve_segments);
        } else if (const auto text = maps.texts.find(shape_ref); text != maps.texts.end()) {
          if (projection) graphic = graphic_from_text_record(text->second, maps);
        } else {
          const auto shape = maps.symbol_shapes.find(shape_ref);
          if (shape == maps.symbol_shapes.end()) {
            package.diagnostics.push_back(detail::disa_blocking(
                "MISSING_OBJECT_REFERENCE",
                "DISA SubPart references a missing Pin, SymbolShape, SymbolText or SymbolAttachment: " + shape_ref, path));
          } else graphic = graphic_from_symbol_shape(*shape->second, maps, &package.diagnostics, path,
                                                      maps.max_curve_segments);
        }
        // 逐次引用保留各自告警和空结果，隐藏图形不能挤掉后续引用的顺序。
        if (projection) projection->values.push_back(std::move(graphic));
      }
    }
  }
}
SymbolLibraryIR project_package(const DisaSymbolPackage& package, const DisaSymbolMaps& maps,
                               GraphicProjection* projection) {
  SymbolLibraryIR library;
  std::size_t extra_attribute_budget = 128U * 1024U * 1024U;
  for (const auto& source_symbol : package.symbols) {
    SymbolIR symbol;
    symbol.id = "disa:symbol:" + encode_id_component(source_symbol.id);
    symbol.name = source_symbol.name.empty() ? source_symbol.id : source_symbol.name;
    symbol.purpose = source_symbol.purpose;
    if (const auto semantics = package.semantic_properties.find(source_symbol.id);
        semantics != package.semantic_properties.end()) symbol.semantics = semantics->second;
    symbol.pin_names = PinDisplayOptions{{}, 1.016};
    std::unordered_set<std::string> owned_attributes;
    const auto subparts = symbol_subparts(source_symbol, package);
    // 属性可被别的符号的引脚复用；只能排除当前符号活动引脚占用的标签。
    std::unordered_set<std::string> pin_attributes;
    for (const auto& subpart : subparts) for (const auto& ref : subpart.shapes) {
      const auto pin = maps.pins.find(ref);
      if (pin == maps.pins.end()) continue;
      // 附加属性允许复用，但长值不能随引脚引用次数无限复制到IR。
      for (const auto& id : pin->second->attributes) {
        const auto& attribute = *maps.attributes.at(id);
        auto bytes = 1024 + 4 * (symbol.id.size() + symbol.name.size() + subpart.name.size() + id.size()) +
            attribute.key.size() + attribute.value.size();
        if (const auto text = maps.texts.find(attribute.text); text != maps.texts.end())
          if (const auto font = maps.fonts.find(text->second->font_definition); font != maps.fonts.end())
            bytes += font->second->font_family.size();
        if (bytes > extra_attribute_budget) throw detail::GeometryResourceLimit("引脚附加属性复制超过128MiB预算");
        extra_attribute_budget -= bytes;
      }
      pin_attributes.insert(pin->second->name_attribute_id);
      pin_attributes.insert(pin->second->number_attribute_id);
      pin_attributes.insert(pin->second->attributes.begin(), pin->second->attributes.end());
    }
    for (const auto& subpart : subparts)
      for (const auto& ref : subpart.shapes) if (maps.attributes.find(ref) != maps.attributes.end()) owned_attributes.insert(ref);
    for (const auto& attribute : package.attributes) {
      if (owned_attributes.find(attribute.id) == owned_attributes.end()) continue;
      if (subparts.size() > 1 || pin_attributes.find(attribute.id) != pin_attributes.end()) continue;
      if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) continue;
      symbol.properties.push_back(property_from_attribute(symbol.id, attribute, maps));
    }
    for (std::size_t index = 0; index < subparts.size(); ++index) {
      const auto& source_subpart = subparts[index];
      const auto first_unit = symbol.units.size();
      if (subparts.size() > 1) {
        append_explicit_subpart(symbol, source_subpart, maps, symbol.name + "_" + std::to_string(index + 1) + "_1", projection);
        for (const auto& ref : source_subpart.shapes) {
          const auto attribute = maps.attributes.find(ref);
          if (attribute == maps.attributes.end() || pin_attributes.find(ref) != pin_attributes.end()) continue;
          if (!attribute->second->text.empty() && maps.texts.find(attribute->second->text) == maps.texts.end()) continue;
          symbol.units.back().properties.push_back(property_from_attribute(symbol.units.back().id, *attribute->second, maps));
        }
      } else if (!is_bare_disa_subpart_name(source_subpart.name) &&
          is_explicit_unit_name(symbol.name, source_subpart.name)) {
        append_explicit_subpart(symbol, source_subpart, maps, source_subpart.name, projection);
      } else {
        append_synthesized_subpart(symbol, source_subpart, maps, projection);
      }
      if (!source_symbol.subparts.empty())
        for (auto unit = first_unit; unit < symbol.units.size(); ++unit) symbol.units[unit].source_subpart = index;
    }
    if (subparts.size() > 1) detail::project_subpart_properties(symbol, detail::common_subpart_properties(source_symbol, maps));
    apply_required_symbol_properties(symbol);
    detail::apply_pin_display_options(symbol);
    library.symbols.push_back(std::move(symbol));
  }
  assert(!projection || projection->next == projection->values.size());
  return library;
}
}  // namespace
void validate_disa_symbol_package(DisaSymbolPackage& package, std::size_t max_curve_segments) {
  validate_package(package, maps_for_package(package, max_curve_segments), nullptr);
}
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package, std::size_t max_curve_segments) {
  return project_package(package, maps_for_package(package, max_curve_segments), nullptr);
}
SymbolLibraryIR detail::validate_and_project_disa_symbol_package(DisaSymbolPackage& package,
                                                                std::size_t max_curve_segments) {
  const auto maps = maps_for_package(package, max_curve_segments);
  GraphicProjection projection;
  validate_package(package, maps, &projection);
  if (has_blocking_disa_diagnostic(package)) return {};
  return project_package(package, maps, &projection);
}
}  // namespace disa_converter
