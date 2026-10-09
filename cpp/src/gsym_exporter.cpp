#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"

#include <optional>

namespace disa_converter {
namespace {

SExprNode atom(std::string value, SExprAtomType type = SExprAtomType::Symbol) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = type;
  node.value = std::move(value);
  if (type != SExprAtomType::String) node.raw = node.value;
  return node;
}

SExprNode symbol(std::string value) { return atom(std::move(value)); }
SExprNode quoted(std::string value) { return atom(std::move(value), SExprAtomType::String); }
SExprNode number(double value) { return atom(format_s_expr_decimal(value), SExprAtomType::Number); }

SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}

void append(std::vector<SExprNode>& items, std::optional<SExprNode> node) {
  if (node) items.push_back(std::move(*node));
}

std::optional<SExprNode> point(std::string head, const std::optional<Point2D>& value) {
  if (!value) return std::nullopt;
  return list({symbol(std::move(head)), number(value->x), number(value->y)});
}

std::optional<SExprNode> placement(const std::optional<Placement2D>& value) {
  if (!value) return std::nullopt;
  return list({symbol("at"), number(value->x), number(value->y), number(value->rotation)});
}

std::optional<SExprNode> stroke(const std::optional<StrokeStyle>& value) {
  if (!value || (!value->width && !value->type && value->visible != false && value->color.empty())) {
    return std::nullopt;
  }
  std::vector<SExprNode> items{symbol("stroke")};
  if (value->visible == false) items.push_back(list({symbol("width"), number(0.0)}));
  else if (value->width) items.push_back(list({symbol("width"), number(*value->width)}));
  if (value->type) items.push_back(list({symbol("type"), symbol(*value->type)}));
  if (!value->color.empty()) {
    std::vector<SExprNode> color{symbol("color")};
    for (double component : value->color) color.push_back(number(component));
    items.push_back(list(std::move(color)));
  }
  return list(std::move(items));
}

std::optional<SExprNode> fill(const std::optional<FillStyle>& value) {
  if (!value || (!value->type && value->color.empty())) return std::nullopt;
  if (value->type == "none" || (value->color.size() == 4 && value->color[3] == 0))
    return list({symbol("fill"), list({symbol("type"), symbol("none")})});
  std::vector<SExprNode> items{symbol("fill")};
  if (value->type) items.push_back(list({symbol("type"), symbol(*value->type)}));
  if (!value->color.empty()) {
    std::vector<SExprNode> color{symbol("color")};
    for (double component : value->color) color.push_back(number(component));
    items.push_back(list(std::move(color)));
  }
  return list(std::move(items));
}

std::optional<SExprNode> effects(const std::optional<TextEffects>& value, bool include_hidden = true) {
  if (!value) return std::nullopt;
  std::vector<SExprNode> items{symbol("effects")};
  if (value->font) {
    std::vector<SExprNode> font{symbol("font")};
    append(font, point("size", value->font->size));
    if (value->font->bold) font.push_back(list({symbol("bold"), symbol(*value->font->bold ? "yes" : "no")}));
    if (value->font->italic) font.push_back(list({symbol("italic"), symbol(*value->font->italic ? "yes" : "no")}));
    if (value->font->face) font.push_back(list({symbol("face"), quoted(*value->font->face)}));
    if (font.size() > 1U) items.push_back(list(std::move(font)));
  }
  if (!value->justify.empty()) {
    std::vector<SExprNode> justify{symbol("justify")};
    for (const auto& entry : value->justify) justify.push_back(symbol(entry));
    items.push_back(list(std::move(justify)));
  }
  if (include_hidden && value->hidden == true) items.push_back(symbol("hide"));
  return items.size() > 1U ? std::optional<SExprNode>(list(std::move(items))) : std::nullopt;
}

SExprNode property(const PropertyIR& value, std::size_t index) {
  std::vector<SExprNode> items{symbol("property"), quoted(value.key), quoted(value.value),
                               list({symbol("id"), number(static_cast<double>(index))})};
  append(items, placement(value.at));
  auto property_effects = value.effects;
  if (value.hidden == true) {
    if (!property_effects) property_effects = TextEffects{};
    property_effects->hidden = true;
  }
  append(items, effects(property_effects));
  return list(std::move(items));
}

SExprNode graphic(const GraphicItemIR& item) {
  const auto& value = item.graphic;
  std::vector<SExprNode> items{symbol(value.kind)};
  if (value.kind == "rectangle") {
    append(items, point("start", value.start));
    append(items, point("end", value.end));
  } else if (value.kind == "polyline" || value.kind == "bezier") {
    std::vector<SExprNode> points{symbol("pts")};
    for (const auto& entry : value.points) points.push_back(*point("xy", entry));
    items.push_back(list(std::move(points)));
  } else if (value.kind == "circle") {
    append(items, point("center", value.center));
    if (value.radius) items.push_back(list({symbol("radius"), number(*value.radius)}));
  } else if (value.kind == "arc") {
    append(items, point("start", value.start));
    append(items, point("mid", value.mid));
    append(items, point("end", value.end));
  } else if (value.kind == "text") {
    items.push_back(quoted(value.value.value_or("")));
    auto at = value.at;
    // 符号图形文本使用十分之一度；父属性和引脚仍使用度。
    if (at) at->rotation *= 10.0;
    append(items, placement(at));
  }
  append(items, stroke(value.stroke));
  append(items, fill(value.fill));
  append(items, effects(value.effects));
  return list(std::move(items));
}

SExprNode pin_text(std::string head, const std::optional<std::string>& value,
                   const std::optional<TextEffects>& text_effects) {
  std::vector<SExprNode> items{symbol(std::move(head)), quoted(value.value_or(""))};
  append(items, effects(text_effects, false));
  return list(std::move(items));
}

SExprNode pin(const PinIR& value) {
  std::vector<SExprNode> items{symbol("pin"), symbol(value.electrical_type), symbol(value.graphic_style)};
  append(items, placement(value.at));
  if (value.length) items.push_back(list({symbol("length"), number(*value.length)}));
  if (value.hidden == true) items.push_back(symbol("hide"));
  if (value.name) items.push_back(pin_text("name", value.name, value.name_effects));
  if (value.number) items.push_back(pin_text("number", value.number, value.number_effects));
  return list(std::move(items));
}

SExprNode unit(const SymbolUnitIR& value, bool positioned_names, bool positioned_numbers) {
  std::vector<SExprNode> items{symbol("symbol"), quoted(value.name)};
  for (const auto& entry : value.graphics) items.push_back(graphic(entry));
  // 子单元只含图形；部件属性外观使用普通文本，键值在父级隐藏属性中保留。
  for (const auto& entry : value.properties) {
    SymbolGraphic text;
    text.kind = "text"; text.value = entry.value; text.at = entry.at.value_or(Placement2D{}); text.effects = entry.effects;
    if (entry.hidden == true) {
      if (!text.effects) text.effects = TextEffects{};
      text.effects->hidden = true;
    }
    items.push_back(graphic({.kind = "text", .graphic = std::move(text)}));
  }
  for (const auto& entry : value.pins) items.push_back(pin(entry));
  for (const auto& entry : value.pins) {
    if (entry.hidden == true) continue;
    const auto label = [&](const std::optional<std::string>& text, const std::optional<Placement2D>& at,
                           const std::optional<TextEffects>& text_effects) {
      if (!text || text->empty() || !at || (text_effects && text_effects->hidden == true)) return;
      SymbolGraphic g;
      g.kind = "text"; g.value = text; g.at = at; g.effects = text_effects;
      items.push_back(graphic({.kind = "text", .graphic = std::move(g)}));
    };
    if (positioned_names) label(entry.name, entry.name_at, entry.name_effects);
    if (positioned_numbers) label(entry.number, entry.number_at, entry.number_effects);
  }
  return list(std::move(items));
}

SExprNode symbol_node(const SymbolIR& value) {
  std::vector<SExprNode> items{symbol("symbol"), quoted(value.name)};
  if (value.pin_names) {
    std::vector<SExprNode> options{symbol("pin_names")};
    if (value.pin_names->offset) options.push_back(list({symbol("offset"), number(*value.pin_names->offset)}));
    if (value.pin_names->hidden == true) options.push_back(symbol("hide"));
    items.push_back(list(std::move(options)));
  }
  if (value.pin_numbers && value.pin_numbers->hidden == true) items.push_back(list({symbol("pin_numbers"), symbol("hide")}));
  items.push_back(list({symbol("in_bom"), symbol("yes")}));
  items.push_back(list({symbol("on_board"), symbol("yes")}));
  for (std::size_t index = 0; index < value.properties.size(); ++index) items.push_back(property(value.properties[index], index));
  for (const auto& entry : value.units)
    items.push_back(unit(entry, value.pin_names && value.pin_names->hidden == true,
                        value.pin_numbers && value.pin_numbers->hidden == true));
  return list(std::move(items));
}

}  // namespace

std::string serialize_gsym(const SymbolLibraryIR& library, bool trailing_newline) {
  std::vector<SExprNode> root{symbol("gsch_symbol_lib"), list({symbol("version"), number(20211014.0)}),
                              list({symbol("generator"), symbol("gsch_symbol_toolkit_cpp")})};
  for (const auto& entry : library.symbols) root.push_back(symbol_node(entry));
  return print_s_expr_document({.expressions = {list(std::move(root))}}, {.trailing_newline = trailing_newline});
}

}  // namespace disa_converter
