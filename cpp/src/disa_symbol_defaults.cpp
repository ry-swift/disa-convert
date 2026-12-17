#include "disa_symbol_defaults.hpp"
#include "disa_symbol_common.hpp"
#include "disa_symbol_geometry.hpp"

#include <algorithm>
#include <tuple>

namespace disa_converter::detail {
namespace {

std::string encode_id_component(std::string value) {
  std::string out;
  for (char ch : value) {
    if (ch == '/') out += "%2F";
    else out.push_back(ch);
  }
  return out;
}

bool has_property(const std::vector<PropertyIR>& properties, std::string_view key) {
  return std::any_of(properties.begin(), properties.end(), [&](const auto& property) { return property.key == key; });
}

TextEffects default_effects(double size) {
  TextEffects effects;
  TextEffects::Font font;
  font.size = Point2D{size, size};
  effects.font = std::move(font);
  return effects;
}

struct Bounds {
  bool has = false;
  double left = 0.0;
  double right = 0.0;
  double top = 0.0;
  double bottom = 0.0;
};

void include(Bounds& bounds, const Point2D& point) {
  if (!bounds.has) {
    bounds = {true, point.x, point.x, point.y, point.y};
    return;
  }
  bounds.left = std::min(bounds.left, point.x);
  bounds.right = std::max(bounds.right, point.x);
  bounds.top = std::max(bounds.top, point.y);
  bounds.bottom = std::min(bounds.bottom, point.y);
}

void include(Bounds& bounds, const std::optional<Placement2D>& placement) {
  if (placement) include(bounds, Point2D{placement->x, placement->y});
}

void include(Bounds& bounds, const SymbolGraphic& graphic) {
  if (graphic.start) include(bounds, *graphic.start);
  if (graphic.end) include(bounds, *graphic.end);
  if (graphic.mid) include(bounds, *graphic.mid);
  if (graphic.center) {
    const double radius = graphic.radius.value_or(0.0);
    include(bounds, {graphic.center->x - radius, graphic.center->y - radius});
    include(bounds, {graphic.center->x + radius, graphic.center->y + radius});
  }
  for (const auto& point : graphic.points) include(bounds, point);
  include(bounds, graphic.at);
}

Bounds symbol_bounds(const SymbolIR& symbol) {
  Bounds bounds;
  for (const auto& unit : symbol.units) for (const auto& graphic : unit.graphics) include(bounds, graphic.graphic);
  if (!bounds.has) for (const auto& unit : symbol.units) for (const auto& pin : unit.pins) include(bounds, pin.at);
  return bounds;
}

PropertyIR default_property(const SymbolIR& symbol, std::string key, std::string value, Placement2D at,
                            bool hidden, double font_size) {
  return {symbol.id + "/property:" + encode_id_component(key),
          std::move(key), std::move(value), at,
          hidden ? std::optional<bool>(true) : std::nullopt,
          default_effects(font_size), true, {}};
}

bool same_attribute_style(const DisaSymbolAttributeRecord& a, const DisaSymbolAttributeRecord& b,
                          const DisaSymbolMaps& maps) {
  if (a.value_visible != b.value_visible || a.fill_color != b.fill_color) return false;
  const DisaSymbolTextRecord empty_text{};
  const DisaFontDefinitionRecord empty_font{};
  const auto ta = maps.texts.find(a.text), tb = maps.texts.find(b.text);
  const auto& x = ta == maps.texts.end() ? empty_text : *ta->second;
  const auto& y = tb == maps.texts.end() ? empty_text : *tb->second;
  // 内嵌字形已绑定部件绝对坐标，不能提升到只绘制一次的父字段。
  if (x.glyphs || y.glyphs || x.font_size != y.font_size) return false;
  const auto fa = maps.fonts.find(x.font_definition), fb = maps.fonts.find(y.font_definition);
  const auto& f = fa == maps.fonts.end() ? empty_font : *fa->second;
  const auto& g = fb == maps.fonts.end() ? empty_font : *fb->second;
  return std::tie(f.align, f.font_family, f.italic, f.weight, f.width, f.char_space, f.line_space) ==
         std::tie(g.align, g.font_family, g.italic, g.weight, g.width, g.char_space, g.line_space);
}

}  // namespace

bool parent_property(std::string_view key) {
  return key == "Reference" || key == "Value" || key == "Footprint" || key == "Datasheet";
}

// 无显式部件时，校验、字段选择和图元投影共享同一组源引用。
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

SymbolValue symbol_value(const DisaSymbolRecord& symbol, const std::vector<DisaSubPartRecord>& subparts,
                         const DisaSymbolMaps& maps, const std::unordered_set<std::string>& pin_attributes) {
  const std::string* name = nullptr;
  const DisaSymbolAttributeRecord* field = nullptr;
  for (const auto& part : subparts) for (const auto& ref : part.shapes) {
    const auto it = maps.attributes.find(ref);
    if (it == maps.attributes.end() || pin_attributes.count(ref)) continue;
    const auto& attr = *it->second;
    if (!name && attr.key == "SymbolName" && !attr.value.empty()) name = &attr.value;
    if (!field && attr.key == "Value") field = &attr;
    if (name && field) return {*name, field};
  }
  const auto& fallback = symbol.name.empty() ? symbol.id : symbol.name;
  return {name ? *name : fallback, field};
}

std::unordered_map<std::string, std::string> common_subpart_properties(
    const DisaSymbolRecord& symbol, const DisaSymbolMaps& maps) {
  std::unordered_map<std::string, std::string> common;
  if (symbol.subparts.size() < 2) return common;
  // Reference只取首源原值，不参与等价合并或后缀推导。
  for (const auto& key : {"Value"}) {
    std::vector<const DisaSymbolAttributeRecord*> attributes;
    for (const auto& part : symbol.subparts) {
      const DisaSymbolAttributeRecord* selected = nullptr;
      bool duplicate = false;
      for (const auto& ref : part.shapes) {
        const auto found = maps.attributes.find(ref);
        if (found == maps.attributes.end() || found->second->key != key) continue;
        if (selected) duplicate = true;
        selected = found->second;
      }
      if (!selected || duplicate || !same_attribute_style(*selected, attributes.empty() ? *selected : *attributes.front(), maps))
        break;
      attributes.push_back(selected);
    }
    if (attributes.size() != symbol.subparts.size()) continue;
    const auto& first = attributes.front()->value;
    if (std::all_of(attributes.begin(), attributes.end(), [&](const auto* a) { return a->value == first; })) {
      common.emplace(key, first);
    }
  }
  return common;
}

void project_subpart_properties(SymbolIR& symbol, const std::unordered_map<std::string, std::string>& common) {
  for (const auto& unit : symbol.units) {
    for (const auto& property : unit.properties) {
      // 同名必需属性按源部件及 Shapes 顺序取首值，不生成额外隐藏字段。
      if (parent_property(property.key) && !has_property(symbol.properties, property.key)) {
        symbol.properties.push_back(property);
        if (property.key == "Reference") continue;
        const auto shared = common.find(property.key);
        if (shared != common.end()) symbol.properties.back().value = shared->second;
        else symbol.properties.back().hidden = true;
      }
    }
  }
  for (auto& unit : symbol.units)
    unit.properties.erase(std::remove_if(unit.properties.begin(), unit.properties.end(),
        [&](const auto& property) { return property.key == "Reference" || common.find(property.key) != common.end(); }),
        unit.properties.end());
}

void apply_pin_display_options(SymbolIR& symbol) {
  const auto all_hidden = [&](bool names) {
    bool any = false;
    for (const auto& unit : symbol.units) for (const auto& pin : unit.pins) {
      if (pin.hidden == true) continue;
      const auto& text = names ? pin.name : pin.number;
      const auto& effects = names ? pin.name_effects : pin.number_effects;
      if (!text || text->empty()) continue;
      any = true;
      // 原生开关作用于整个符号；位置不能改变标签归属或源显隐。
      if (!effects || effects->hidden != true) return false;
    }
    return any;
  };
  if (!symbol.pin_names) symbol.pin_names = PinDisplayOptions{};
  symbol.pin_names->hidden = all_hidden(true);
  symbol.pin_numbers = PinDisplayOptions{all_hidden(false), {}};
}

void apply_required_symbol_properties(SymbolIR& symbol, const std::string& value) {
  const auto bounds = symbol_bounds(symbol);
  const double center = bounds.has ? (bounds.left + bounds.right) / 2.0 : 0.0;
  const double top = bounds.has ? bounds.top : 0.0;
  const double bottom = bounds.has ? bounds.bottom : 0.0;
  // 图框与网络标识不额外显示合成位号/名称；显式源属性保持原可见性。
  const bool non_component = is_non_component_purpose(symbol.purpose);
  std::vector<PropertyIR> required;
  const auto add = [&](std::string key, const std::string& fallback, Placement2D at, bool hidden, double size) {
    const auto found = std::find_if(symbol.properties.begin(), symbol.properties.end(),
                                    [&](const auto& p) { return p.key == key; });
    if (found == symbol.properties.end())
      required.push_back(default_property(symbol, std::move(key), fallback, at, hidden, size));
    else required.push_back(std::move(*found));
  };
  // 四个父字段的顺序即目标编号。
  add("Reference", "", {center, top + 1.27, 0.0}, true, 1.27);
  add("Value", value, {center, bottom - 1.27, 0.0}, non_component, 1.778);
  add("Footprint", "", {}, true, 1.524);
  add("Datasheet", "", {}, true, 1.524);
  // 用途取自符号本身，同名的业务属性仍按源部件处理。
  if (is_network_purpose(symbol.purpose))
    required.push_back(default_property(symbol, "Purpose", symbol.purpose, {}, true, 1.524));
  symbol.properties = std::move(required);
}

}  // namespace disa_converter::detail
