#include "disa_symbol_defaults.hpp"

#include <algorithm>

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
  return {.id = symbol.id + "/property:" + encode_id_component(key),
          .key = std::move(key),
          .value = std::move(value),
          .at = at,
          .hidden = hidden ? std::optional<bool>(true) : std::nullopt,
          .effects = default_effects(font_size),
          .synthesized = true};
}

}  // namespace

void project_subpart_properties(SymbolIR& symbol) {
  for (std::size_t index = 0; index < symbol.units.size(); ++index) {
    const auto& unit = symbol.units[index];
    const auto prefix = "DISA.SubPart." + std::to_string(index + 1) + ".";
    const auto preserve = [&](const std::string& key, const std::string& value) {
      symbol.properties.push_back({.id = symbol.id + "/property:" + key, .key = key, .value = value,
                                   .at = Placement2D{}, .hidden = true, .effects = default_effects(1.27)});
    };
    preserve(prefix + "Name", unit.source_name);
    for (std::size_t attribute = 0; attribute < unit.properties.size(); ++attribute) {
      const auto& property = unit.properties[attribute];
      // 同名必需属性按源部件及 Shapes 顺序取首值，原始键值仍逐项保留。
      if ((property.key == "Reference" || property.key == "Value" || property.key == "Footprint" ||
           property.key == "Datasheet") && !has_property(symbol.properties, property.key))
        symbol.properties.push_back(property);
      const auto attribute_prefix = prefix + "Attribute." + std::to_string(attribute + 1) + ".";
      preserve(attribute_prefix + "Key", property.key);
      preserve(attribute_prefix + "Value", property.value);
    }
  }
}

void apply_pin_display_options(SymbolIR& symbol) {
  const auto positioned = [&](bool names) {
    bool any = false;
    for (const auto& unit : symbol.units) for (const auto& pin : unit.pins) {
      if (pin.hidden == true) continue;
      const auto& text = names ? pin.name : pin.number;
      const auto& at = names ? pin.name_at : pin.number_at;
      if (!text || text->empty()) continue;
      any = true;
      // 标签必须完整定位，才能全局隐藏原生标签；混合位置不能输出两套文字。
      if (!at) return false;
    }
    return any;
  };
  if (!symbol.pin_names) symbol.pin_names = PinDisplayOptions{};
  symbol.pin_names->hidden = positioned(true);
  symbol.pin_numbers = PinDisplayOptions{.hidden = positioned(false)};
}

void apply_required_symbol_properties(SymbolIR& symbol) {
  const auto bounds = symbol_bounds(symbol);
  const double center = bounds.has ? (bounds.left + bounds.right) / 2.0 : 0.0;
  const double top = bounds.has ? bounds.top : 0.0;
  const double bottom = bounds.has ? bounds.bottom : 0.0;
  std::vector<PropertyIR> required;
  if (!has_property(symbol.properties, "Reference"))
    required.push_back(default_property(symbol, "Reference", "U", {center, top + 1.27, 0.0}, false, 1.27));
  if (!has_property(symbol.properties, "Value"))
    required.push_back(default_property(symbol, "Value", symbol.name, {center, bottom - 1.27, 0.0}, false, 1.778));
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
