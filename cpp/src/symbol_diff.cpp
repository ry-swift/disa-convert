#include "kicad_interop/symbol.hpp"

#include <cmath>
#include <sstream>

namespace kicad_interop {
namespace {

// 语义 diff 用确定性 JSON 片段表达 before/after，方便 CLI 诊断直接落到 stdout。它只比较当前 IR
// 已支持的语义，不覆盖 unknown_entries、原始字段顺序或 KiCad 排版差异。
std::string json_escape(std::string_view value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '\\')
      out += "\\\\";
    else if (ch == '"')
      out += "\\\"";
    else if (ch == '\n')
      out += "\\n";
    else
      out.push_back(ch);
  }
  return out;
}

std::string string_json(std::string_view value) {
  return "\"" + json_escape(value) + "\"";
}
std::string bool_json(bool value) {
  return value ? "true" : "false";
}

std::string number_json(double value) {
  const double rounded = std::round(value * 10000.0) / 10000.0;
  return format_s_expr_decimal(rounded == 0.0 ? 0.0 : rounded);
}

std::string optional_string_json(const std::optional<std::string>& value) {
  return value ? string_json(*value) : "null";
}

std::string optional_bool_json(const std::optional<bool>& value) {
  return value ? bool_json(*value) : "null";
}
std::string optional_number_json(const std::optional<double>& value) {
  return value ? number_json(*value) : "null";
}

void add_change(std::vector<SymbolSemanticChange>& changes, std::string path, std::string before, std::string after) {
  if (before != after) changes.push_back({std::move(path), std::move(before), std::move(after)});
}

std::string point_json(const std::optional<KicadPoint>& point) {
  if (!point) return "null";
  return "{\"x\":" + number_json(point->x) + ",\"y\":" + number_json(point->y) + "}";
}

std::string at_json(const std::optional<KicadAt>& at) {
  if (!at) return "null";
  return "{\"x\":" + number_json(at->x) + ",\"y\":" + number_json(at->y) +
         ",\"rotation\":" + number_json(at->rotation) + "}";
}

std::string color_json(const std::vector<double>& color) {
  std::string out = "[";
  for (std::size_t index = 0; index < color.size(); ++index) {
    if (index != 0) out += ",";
    out += number_json(color[index]);
  }
  out += "]";
  return out;
}

std::string pin_display_json(const std::optional<PinDisplayOptions>& options) {
  if (!options) return "null";
  std::ostringstream out;
  out << "{\"hidden\":" << optional_bool_json(options->hidden)
      << ",\"offset\":" << optional_number_json(options->offset) << "}";
  return out.str();
}

std::string text_effects_json(const std::optional<TextEffects>& effects) {
  if (!effects) return "null";
  std::ostringstream out;
  out << "{";
  if (effects->font) {
    out << "\"font\":{\"size\":" << point_json(effects->font->size)
        << ",\"bold\":" << optional_bool_json(effects->font->bold)
        << ",\"italic\":" << optional_bool_json(effects->font->italic)
        << ",\"face\":" << optional_string_json(effects->font->face) << "},";
  }
  out << "\"justify\":[";
  for (std::size_t index = 0; index < effects->justify.size(); ++index) {
    if (index != 0) out << ',';
    out << string_json(effects->justify[index]);
  }
  out << "],\"hidden\":" << optional_bool_json(effects->hidden) << "}";
  return out.str();
}

std::string stroke_json(const std::optional<StrokeStyle>& stroke) {
  if (!stroke) return "null";
  const bool is_visible = stroke->visible.value_or(!stroke->width || std::abs(*stroke->width) > 1e-12);
  const std::string visible = is_visible ? "true" : "false";
  return "{\"width\":" + optional_number_json(stroke->width) + ",\"type\":" + optional_string_json(stroke->type) +
         ",\"visible\":" + visible + ",\"color\":" + color_json(stroke->color) + "}";
}

std::string fill_json(const std::optional<FillStyle>& fill) {
  if (!fill) return "null";
  return "{\"type\":" + optional_string_json(fill->type) + ",\"color\":" + color_json(fill->color) + "}";
}

std::string points_json(const std::vector<KicadPoint>& points) {
  std::string out = "[";
  for (std::size_t index = 0; index < points.size(); ++index) {
    if (index != 0) out += ",";
    out += "{\"x\":" + number_json(points[index].x) + ",\"y\":" + number_json(points[index].y) + "}";
  }
  out += "]";
  return out;
}

std::string graphic_geometry_json(const SymbolGraphicAst& ast) {
  if (ast.kind == "rectangle") {
    return "{\"start\":" + point_json(ast.start) + ",\"end\":" + point_json(ast.end) + "}";
  }
  if (ast.kind == "polyline" || ast.kind == "bezier") {
    return "{\"points\":" + points_json(ast.points) + "}";
  }
  if (ast.kind == "circle") {
    return "{\"center\":" + point_json(ast.center) + ",\"radius\":" + optional_number_json(ast.radius) + "}";
  }
  if (ast.kind == "arc") {
    return "{\"start\":" + point_json(ast.start) + ",\"mid\":" + point_json(ast.mid) +
           ",\"end\":" + point_json(ast.end) + "}";
  }
  if (ast.kind == "text") {
    return "{\"value\":" + optional_string_json(ast.value) + ",\"at\":" + at_json(ast.at) + "}";
  }
  return "{}";
}

void compare_property(std::vector<SymbolSemanticChange>& changes, const PropertyIR& before, const PropertyIR& after,
                      const std::string& path) {
  add_change(changes, path + ".key", string_json(before.key), string_json(after.key));
  add_change(changes, path + ".value", string_json(before.value), string_json(after.value));
  add_change(changes, path + ".at", at_json(before.at), at_json(after.at));
  add_change(changes, path + ".hidden", optional_bool_json(before.hidden), optional_bool_json(after.hidden));
  add_change(changes, path + ".effects", text_effects_json(before.effects), text_effects_json(after.effects));
}

void compare_graphic(std::vector<SymbolSemanticChange>& changes, const GraphicItemIR& before,
                     const GraphicItemIR& after, const std::string& path) {
  add_change(changes, path + ".kind", string_json(before.kind), string_json(after.kind));
  add_change(changes, path + ".geometry", graphic_geometry_json(before.ast), graphic_geometry_json(after.ast));
  add_change(changes, path + ".stroke", stroke_json(before.ast.stroke), stroke_json(after.ast.stroke));
  add_change(changes, path + ".fill", fill_json(before.ast.fill), fill_json(after.ast.fill));
  add_change(changes, path + ".effects", text_effects_json(before.ast.effects), text_effects_json(after.ast.effects));
}

void compare_pin(std::vector<SymbolSemanticChange>& changes, const PinIR& before, const PinIR& after,
                 const std::string& path) {
  add_change(changes, path + ".electricalType", string_json(before.electrical_type),
             string_json(after.electrical_type));
  add_change(changes, path + ".graphicStyle", string_json(before.graphic_style), string_json(after.graphic_style));
  add_change(changes, path + ".at", at_json(before.at), at_json(after.at));
  add_change(changes, path + ".length", optional_number_json(before.length), optional_number_json(after.length));
  add_change(changes, path + ".hidden", optional_bool_json(before.hidden), optional_bool_json(after.hidden));
  add_change(changes, path + ".name", optional_string_json(before.name), optional_string_json(after.name));
  add_change(changes, path + ".number", optional_string_json(before.number), optional_string_json(after.number));
  add_change(changes, path + ".nameEffects", text_effects_json(before.name_effects),
             text_effects_json(after.name_effects));
  add_change(changes, path + ".numberEffects", text_effects_json(before.number_effects),
             text_effects_json(after.number_effects));
  add_change(changes, path + ".nameAt", at_json(before.name_at), at_json(after.name_at));
  add_change(changes, path + ".numberAt", at_json(before.number_at), at_json(after.number_at));
}

template <typename Item, typename CompareFn>
void compare_array(std::vector<SymbolSemanticChange>& changes, const std::vector<Item>& before,
                   const std::vector<Item>& after, const std::string& path, CompareFn compare) {
  // 当前 IR 把数组顺序视为语义的一部分；如果未来改为按 id 匹配，必须同步更新 diff 诊断含义和
  // 回归 fixture，避免调用方误读变化路径。
  add_change(changes, path + ".length", number_json(static_cast<double>(before.size())),
             number_json(static_cast<double>(after.size())));
  const std::size_t count = std::min(before.size(), after.size());
  for (std::size_t index = 0; index < count; ++index)
    compare(changes, before[index], after[index], path + "[" + std::to_string(index) + "]");
}

void compare_unit(std::vector<SymbolSemanticChange>& changes, const SymbolUnitIR& before, const SymbolUnitIR& after,
                  const std::string& path) {
  add_change(changes, path + ".name", string_json(before.name), string_json(after.name));
  compare_array(changes, before.graphics, after.graphics, path + ".graphics", compare_graphic);
  compare_array(changes, before.pins, after.pins, path + ".pins", compare_pin);
}

void compare_symbol(std::vector<SymbolSemanticChange>& changes, const SymbolIR& before, const SymbolIR& after,
                    const std::string& path) {
  add_change(changes, path + ".name", string_json(before.name), string_json(after.name));
  add_change(changes, path + ".extends", optional_string_json(before.extends_name),
             optional_string_json(after.extends_name));
  add_change(changes, path + ".pinNames", pin_display_json(before.pin_names), pin_display_json(after.pin_names));
  add_change(changes, path + ".pinNumbers", pin_display_json(before.pin_numbers), pin_display_json(after.pin_numbers));
  compare_array(changes, before.properties, after.properties, path + ".properties", compare_property);
  compare_array(changes, before.units, after.units, path + ".units", compare_unit);
}

}  // namespace

std::vector<SymbolSemanticChange> diff_symbol_library_semantics(const SymbolLibraryIR& before,
                                                                const SymbolLibraryIR& after) {
  std::vector<SymbolSemanticChange> changes;
  compare_array(changes, before.symbols, after.symbols, "$.symbols", compare_symbol);
  return changes;
}

}  // namespace kicad_interop
