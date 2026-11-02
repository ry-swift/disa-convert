#include "disa_symbol_defaults.hpp"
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

std::string unit_suffix(std::size_t index) {
  std::string suffix;
  do {
    suffix.insert(suffix.begin(), static_cast<char>('A' + index % 26));
    index /= 26;
    if (index == 0) break;
    --index;
  } while (true);
  return suffix;
}

}  // namespace

std::unordered_map<std::string, std::string> common_subpart_properties(
    const DisaSymbolRecord& symbol, const DisaSymbolMaps& maps) {
  std::unordered_map<std::string, std::string> common;
  if (symbol.subparts.size() < 2) return common;
  for (const auto& key : {"Reference", "Value"}) {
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
      continue;
    }
    if (std::string_view(key) != "Reference") continue;
    std::string prefix;
    bool matches = true;
    for (std::size_t i = 0; i < attributes.size(); ++i) {
      const auto suffix = "?" + unit_suffix(i);
      const auto& value = attributes[i]->value;
      if (symbol.subparts[i].name != suffix.substr(1) || value.size() <= suffix.size() ||
          value.compare(value.size() - suffix.size(), suffix.size(), suffix) != 0) { matches = false; break; }
      const auto candidate = value.substr(0, value.size() - suffix.size());
      if (i == 0) prefix = candidate;
      else if (candidate != prefix) { matches = false; break; }
    }
    if (matches) common.emplace(key, std::move(prefix));
  }
  return common;
}

void project_subpart_properties(SymbolIR& symbol, const std::unordered_map<std::string, std::string>& common) {
  for (const auto& unit : symbol.units) {
    for (const auto& property : unit.properties) {
      // 同名必需属性按源部件及 Shapes 顺序取首值，不生成额外隐藏字段。
      if ((property.key == "Reference" || property.key == "Value" || property.key == "Footprint" ||
           property.key == "Datasheet") && !has_property(symbol.properties, property.key)) {
        symbol.properties.push_back(property);
        const auto shared = common.find(property.key);
        if (shared != common.end()) symbol.properties.back().value = shared->second;
        else symbol.properties.back().hidden = true;
      }
    }
  }
  for (auto& unit : symbol.units)
    unit.properties.erase(std::remove_if(unit.properties.begin(), unit.properties.end(),
        [&](const auto& property) { return common.find(property.key) != common.end(); }), unit.properties.end());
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

void apply_required_symbol_properties(SymbolIR& symbol) {
  const auto bounds = symbol_bounds(symbol);
  const double center = bounds.has ? (bounds.left + bounds.right) / 2.0 : 0.0;
  const double top = bounds.has ? bounds.top : 0.0;
  const double bottom = bounds.has ? bounds.bottom : 0.0;
  // 图框与网络标识不额外显示合成位号/名称；显式源属性保持原可见性。
  const bool non_component = symbol.purpose == "Drawing" || symbol.purpose == "Netflag" || symbol.purpose == "Netport" || symbol.purpose == "NoneElectric";
  std::vector<PropertyIR> required;
  if (!has_property(symbol.properties, "Reference"))
    required.push_back(default_property(symbol, "Reference", "", {center, top + 1.27, 0.0}, true, 1.27));
  if (!has_property(symbol.properties, "Value"))
    required.push_back(default_property(symbol, "Value", symbol.name, {center, bottom - 1.27, 0.0}, non_component, 1.778));
  if (!has_property(symbol.properties, "Footprint"))
    required.push_back(default_property(symbol, "Footprint", "", {}, true, 1.524));
  if (!has_property(symbol.properties, "Datasheet"))
    required.push_back(default_property(symbol, "Datasheet", "", {}, true, 1.524));
  required.insert(required.end(), symbol.properties.begin(), symbol.properties.end());
  // 必需属性固定占用 0～3；其余属性保持原顺序。
  const auto rank = [](const PropertyIR& p) {
    if (p.key == "Reference") return 0;
    if (p.key == "Value") return 1;
    if (p.key == "Footprint") return 2;
    if (p.key == "Datasheet") return 3;
    return 4;
  };
  std::stable_sort(required.begin(), required.end(), [&](const auto& a, const auto& b) { return rank(a) < rank(b); });
  symbol.properties = std::move(required);
}

}  // namespace disa_converter::detail
