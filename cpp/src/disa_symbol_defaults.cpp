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
  symbol.properties = std::move(required);
}

}  // namespace disa_converter::detail
