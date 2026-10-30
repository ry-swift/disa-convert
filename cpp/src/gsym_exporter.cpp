#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_semantic_properties.hpp"
#include "disa_geometry.hpp"

#include <cmath>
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

std::string item_path(const std::string& parent, std::size_t index) {
  return parent + "/" + std::to_string(index);
}

void record_binding(std::vector<detail::SemanticBinding>& bindings, std::string type, const std::string& id,
          std::string path) {
  if (!id.empty()) bindings.push_back({std::move(type), id, std::move(path)});
}

std::optional<SExprNode> point(std::string head, const std::optional<Point2D>& value) {
  if (!value) return std::nullopt;
  return list({symbol(std::move(head)), number(value->x), number(value->y)});
}

std::optional<SExprNode> placement(const std::optional<Placement2D>& value) {
  if (!value) return std::nullopt;
  // 坐标精度升级不改变既有角度量化及文字十分之一度编码。
  return list({symbol("at"), number(value->x), number(value->y),
               number(std::round(value->rotation * 10000.0) / 10000.0)});
}

std::optional<SExprNode> color(const std::vector<double>& value) {
  if (value.empty()) return std::nullopt;
  const bool unspecified = value.size() == 4 && value[0] == 0 && value[1] == 0 && value[2] == 0 && value[3] == 0;
  std::vector<SExprNode> items{symbol("color")};
  // 全零是目标的主题色哨兵；全透明时 RGB 不影响合成，改蓝分量以保留透明语义。
  for (std::size_t i = 0; i < value.size(); ++i)
    items.push_back(number(std::round((unspecified && i == 2 ? 1.0 : value[i]) * 10000.0) / 10000.0));
  return list(std::move(items));
}

std::optional<SExprNode> stroke(const std::optional<StrokeStyle>& value) {
  if (!value || (!value->width && !value->type && value->visible != false && value->color.empty())) {
    return std::nullopt;
  }
  std::vector<SExprNode> items{symbol("stroke")};
  if (value->visible == false) items.push_back(list({symbol("width"), number(0.0)}));
  else if (value->width) items.push_back(list({symbol("width"), number(*value->width)}));
  if (value->type) items.push_back(list({symbol("type"), symbol(*value->type)}));
  append(items, color(value->color));
  return list(std::move(items));
}

std::optional<SExprNode> fill(const std::optional<FillStyle>& value) {
  if (!value || (!value->type && value->color.empty())) return std::nullopt;
  if (value->polygons || value->type == "none" || (value->color.size() == 4 && value->color[3] == 0))
    return list({symbol("fill"), list({symbol("type"), symbol("none")})});
  std::vector<SExprNode> items{symbol("fill")};
  if (value->type) items.push_back(list({symbol("type"), symbol(*value->type)}));
  append(items, color(value->color));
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
    if (value->font->thickness) font.push_back(list({symbol("thickness"), number(*value->font->thickness)}));
    append(font, color(value->font->color));
    if (font.size() > 1U) items.push_back(list(std::move(font)));
  }
  if (!value->justify.empty()) {
    std::vector<SExprNode> justify{symbol("justify")};
    for (const auto& entry : value->justify) justify.push_back(symbol(entry));
    items.push_back(list(std::move(justify)));
  }
  if (include_hidden && (value->hidden == true || value->glyphs)) items.push_back(symbol("hide"));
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

SExprNode pin(const PinIR& value, const std::string& path, std::vector<detail::SemanticBinding>& bindings) {
  std::vector<SExprNode> items{symbol("pin"), symbol(value.electrical_type), symbol(value.graphic_style)};
  record_binding(bindings, "Pin", value.source_id, path);
  append(items, placement(value.at));
  if (value.length) items.push_back(list({symbol("length"), number(*value.length)}));
  if (value.hidden == true) items.push_back(symbol("hide"));
  if (value.name) {
    record_binding(bindings, "SymbolAttribute", value.name_source_id, item_path(path, items.size()));
    items.push_back(pin_text("name", value.name, value.name_effects));
  }
  if (value.number) {
    record_binding(bindings, "SymbolAttribute", value.number_source_id, item_path(path, items.size()));
    items.push_back(pin_text("number", value.number, value.number_effects));
  }
  return list(std::move(items));
}

void glyphs(std::vector<SExprNode>& items, const std::optional<TextEffects>& fx, const std::string& type,
            const std::string& id, const std::string& path, std::vector<detail::SemanticBinding>& bindings,
            std::size_t& budget, bool hidden = false) {
  if (!fx || !fx->glyphs) return;
  const bool transparent = fx->font && fx->font->color.size() == 4 && fx->font->color[3] == 0;
  for (const auto& polygon : *fx->glyphs) {
    const auto bytes = id.size() * 3 + 512 + polygon.size() * 256;
    if (bytes > budget) throw detail::GeometryResourceLimit("字形投影复制超过128MiB预算");
    budget -= bytes;
    if (hidden || fx->hidden == true || transparent) continue;
    SymbolGraphic glyph{.kind = "polyline", .points = polygon,
        .stroke = StrokeStyle{.width = 0, .type = "solid", .visible = false, .color = {0, 0, 0, 0}},
        .fill = FillStyle{.type = "outline", .color = fx->font ? fx->font->color : std::vector<double>{}}};
    record_binding(bindings, type, id, item_path(path, items.size()));
    items.push_back(graphic({.kind = "polyline", .graphic = std::move(glyph)}));
  }
}

SExprNode unit(const SymbolUnitIR& value, const std::vector<PropertyIR>* root_properties, bool positioned_names, bool positioned_numbers,
               const std::string& path, std::vector<detail::SemanticBinding>& bindings, std::size_t& glyph_budget) {
  std::vector<SExprNode> items{symbol("symbol"), quoted(value.name)};
  if (root_properties) for (const auto& entry : *root_properties)
    glyphs(items, entry.effects, "SymbolAttribute", entry.source_id, path, bindings, glyph_budget, entry.hidden == true);
  for (const auto& entry : value.graphics) {
    record_binding(bindings, entry.source_type, entry.source_id, item_path(path, items.size()));
    items.push_back(graphic(entry));
    const auto& pattern = entry.graphic.fill;
    if (pattern && pattern->polygons) for (const auto& polygon : *pattern->polygons) {
      const auto bytes = entry.source_id.size() * 3 + 512 + polygon.size() * 256;
      if (bytes > glyph_budget) throw detail::GeometryResourceLimit("填充投影复制超过128MiB预算");
      glyph_budget -= bytes;
      SymbolGraphic piece{.kind = "polyline", .points = polygon,
          .stroke = StrokeStyle{.width = 0, .type = "solid", .visible = false, .color = {0, 0, 0, 0}},
          .fill = FillStyle{.type = "outline", .color = pattern->color}};
      record_binding(bindings, entry.source_type, entry.source_id, item_path(path, items.size()));
      items.push_back(graphic({.kind = "polyline", .graphic = std::move(piece)}));
    }
    glyphs(items, entry.graphic.effects, entry.source_type, entry.source_id, path, bindings, glyph_budget);
  }
  // 子单元只含图形；部件属性按源位置输出普通文本。
  for (const auto& entry : value.properties) {
    SymbolGraphic text;
    text.kind = "text"; text.value = entry.value; text.at = entry.at.value_or(Placement2D{}); text.effects = entry.effects;
    if (entry.hidden == true) {
      if (!text.effects) text.effects = TextEffects{};
      text.effects->hidden = true;
    }
    record_binding(bindings, "SymbolAttribute", entry.source_id, item_path(path, items.size()));
    const auto fx = text.effects;
    items.push_back(graphic({.kind = "text", .graphic = std::move(text)}));
    glyphs(items, fx, "SymbolAttribute", entry.source_id, path, bindings, glyph_budget);
  }
  for (const auto& source_pin : value.pins) for (const auto& attribute : source_pin.attributes) {
    SymbolGraphic text;
    text.kind = "text"; text.value = attribute.value; text.at = attribute.at.value_or(Placement2D{});
    text.effects = attribute.effects;
    if (attribute.hidden == true) {
      if (!text.effects) text.effects = TextEffects{};
      text.effects->hidden = true;
    }
    record_binding(bindings, "SymbolAttribute", attribute.source_id, item_path(path, items.size()));
    const auto fx = text.effects;
    items.push_back(graphic({.kind = "text", .graphic = std::move(text)}));
    glyphs(items, fx, "SymbolAttribute", attribute.source_id, path, bindings, glyph_budget);
  }
  for (const auto& entry : value.pins) items.push_back(pin(entry, item_path(path, items.size()), bindings));
  for (const auto& entry : value.pins) {
    if (entry.hidden == true) continue;
    const auto label = [&](const std::optional<std::string>& text, const std::optional<Placement2D>& at,
                           const std::optional<TextEffects>& text_effects, const std::string& source_id) {
      if (!text || text->empty() || !at || (text_effects && text_effects->hidden == true)) return;
      SymbolGraphic g;
      g.kind = "text"; g.value = text; g.at = at; g.effects = text_effects;
      record_binding(bindings, "SymbolAttribute", source_id, item_path(path, items.size()));
      items.push_back(graphic({.kind = "text", .graphic = std::move(g)}));
      glyphs(items, text_effects, "SymbolAttribute", source_id, path, bindings, glyph_budget);
    };
    if (positioned_names) label(entry.name, entry.name_at, entry.name_effects, entry.name_source_id);
    if (positioned_numbers) label(entry.number, entry.number_at, entry.number_effects, entry.number_source_id);
  }
  return list(std::move(items));
}

SExprNode symbol_node(const SymbolIR& value, std::size_t& output_budget, std::size_t& glyph_budget) {
  std::vector<SExprNode> items{symbol("symbol"), quoted(value.name)};
  std::vector<detail::SemanticBinding> bindings;
  if (value.pin_names) {
    std::vector<SExprNode> options{symbol("pin_names")};
    if (value.pin_names->offset) options.push_back(list({symbol("offset"), number(*value.pin_names->offset)}));
    if (value.pin_names->hidden == true) options.push_back(symbol("hide"));
    items.push_back(list(std::move(options)));
  }
  if (value.pin_numbers && value.pin_numbers->hidden == true) items.push_back(list({symbol("pin_numbers"), symbol("hide")}));
  const bool non_component = value.purpose == "Drawing" || value.purpose == "Netflag" || value.purpose == "Netport" || value.purpose == "NoneElectric";
  items.push_back(list({symbol("in_bom"), symbol(non_component ? "no" : "yes")}));
  items.push_back(list({symbol("on_board"), symbol(non_component ? "no" : "yes")}));
  for (std::size_t index = 0; index < value.properties.size(); ++index) {
    record_binding(bindings, "SymbolAttribute", value.properties[index].source_id, item_path("$", items.size()));
    items.push_back(property(value.properties[index], index));
  }
  for (const auto& entry : value.units) {
    if (entry.source_subpart)
      record_binding(bindings, "SubPart", std::to_string(*entry.source_subpart), item_path("$", items.size()));
    items.push_back(unit(entry, &entry == &value.units.front() ? &value.properties : nullptr,
                        value.pin_names && value.pin_names->hidden == true,
                        value.pin_numbers && value.pin_numbers->hidden == true,
                        item_path("$", items.size()), bindings, glyph_budget));
  }
  auto node = list(std::move(items));
  detail::append_semantic_properties(node, value.semantics, bindings, true, &output_budget);
  return node;
}

}  // namespace

std::string serialize_gsym(const SymbolLibraryIR& library, bool trailing_newline) {
  std::vector<SExprNode> root{symbol("gsch_symbol_lib"), list({symbol("version"), number(20211014.0)}),
                              list({symbol("generator"), symbol("gsch_symbol_toolkit_cpp")})};
  std::size_t output_budget = 256U * 1024U * 1024U - 4096;
  std::size_t glyph_budget = 128U * 1024U * 1024U;
  for (const auto& entry : library.symbols) root.push_back(symbol_node(entry, output_budget, glyph_budget));
  return print_s_expr_document({.expressions = {list(std::move(root))}}, {.trailing_newline = trailing_newline});
}

}  // namespace disa_converter
