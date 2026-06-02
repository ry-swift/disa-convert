#include "kicad_interop/symbol.hpp"

#include <initializer_list>
#include <stdexcept>
#include <string_view>

namespace kicad_interop {
namespace {
// symbol parser 只解释当前支持的 KiCad/GSch 字段，并把其余 list 原样保存到 UnknownKiCadEntry。
// 这种“认识的字段进入 typed AST，不认识的字段保留 CST”的策略，是未来 KiCad 版本兼容和 GSch
// 回写保真的基础。
bool list_has_head(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().is_atom() &&
         node.items.front().value == head;
}
std::string list_head(const SExprNode& list) {
  return list.is_list() && !list.items.empty() && list.items.front().is_atom() ? list.items.front().value : "";
}
const SExprNode* atom_at(const SExprNode& list, std::size_t index) {
  if (!list.is_list() || index >= list.items.size() || !list.items[index].is_atom()) {
    return nullptr;
  }
  return &list.items[index];
}
std::optional<std::string> atom_value(const SExprNode& list, std::size_t index) {
  const auto* atom = atom_at(list, index);
  return atom ? std::optional<std::string>(atom->value) : std::nullopt;
}
std::optional<double> number_value(const SExprNode& list, std::size_t index) {
  const auto value = atom_value(list, index);
  if (!value) {
    return std::nullopt;
  }
  try {
    std::size_t parsed = 0;
    const double result = std::stod(*value, &parsed);
    return parsed == value->size() ? std::optional<double>(result) : std::nullopt;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}
std::optional<bool> boolean_atom_value(const SExprNode& list, std::size_t index) {
  const auto value = atom_value(list, index);
  if (value && *value == "yes") {
    return true;
  }
  if (value && *value == "no") {
    return false;
  }
  return std::nullopt;
}
bool has_flag_atom(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) {
    return false;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list.items[index].is_atom() && list.items[index].value == head) {
      return true;
    }
  }
  return false;
}
const SExprNode* first_child_list(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) {
    return nullptr;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, head)) {
      return &child;
    }
  }
  return nullptr;
}
std::optional<bool> optional_boolean_child(const SExprNode& list, std::string_view head) {
  const auto* child = first_child_list(list, head);
  return child ? boolean_atom_value(*child, 1) : std::nullopt;
}
std::optional<bool> optional_boolean_or_flag_child(const SExprNode& list, std::string_view head) {
  const auto explicit_value = optional_boolean_child(list, head);
  if (explicit_value) {
    return explicit_value;
  }
  return has_flag_atom(list, head) ? std::optional<bool>(true) : std::nullopt;
}
bool is_known(std::string_view head, std::initializer_list<std::string_view> known) {
  for (const auto item : known) {
    if (item == head) {
      return true;
    }
  }
  return false;
}
std::vector<UnknownKiCadEntry> collect_unknown_entries(
    const SExprNode& list,
    std::initializer_list<std::string_view> known) {
  std::vector<UnknownKiCadEntry> entries;
  if (!list.is_list()) {
    return entries;
  }
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (child.is_list()) {
      const auto head = list_head(child);
      if (!head.empty() && !is_known(head, known)) {
        entries.push_back({head, child});
      }
    }
  }
  return entries;
}
SymbolSourceRef source_ref(const SExprNode& list) {
  return {.span = list.span, .source_text = list.source_text};
}
LosslessSemanticSource parse_lossless_source(const SExprNode& list) {
  // lossless 扩展必须显式声明 schema、format 和 content；任意未知 KiCad 节点不能被自动当成可恢复
  // 原文，否则未来字段可能被错误解释为跨格式回转凭据。
  const auto* schema_version = first_child_list(list, "schema_version");
  const auto* format_id = first_child_list(list, "format_id");
  const auto* content = first_child_list(list, "content");
  auto schema_value = schema_version ? atom_value(*schema_version, 1) : std::optional<std::string>("1.0");
  auto format_value = format_id ? atom_value(*format_id, 1) : std::nullopt;
  auto content_value = content ? atom_value(*content, 1) : std::nullopt;
  if (!schema_value || !format_value || !content_value || *schema_value != "1.0" || format_value->empty() ||
      content_value->empty()) {
    throw SExprParseError("Invalid kicad_interop_lossless extension", list.span.start);
  }
  return {
      .schema_version = *schema_value,
      .format_id = *format_value,
      .content = *content_value,
  };
}
std::optional<KicadPoint> parse_point(const SExprNode& list) {
  const auto x = number_value(list, 1);
  const auto y = number_value(list, 2);
  return x && y ? std::optional<KicadPoint>(KicadPoint{*x, *y}) : std::nullopt;
}
std::optional<KicadAt> parse_at(const SExprNode& list) {
  const auto point = parse_point(list);
  return point ? std::optional<KicadAt>(KicadAt{point->x, point->y, number_value(list, 3).value_or(0.0)}) : std::nullopt;
}
std::vector<KicadPoint> parse_pts(const SExprNode& list) {
  std::vector<KicadPoint> points;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "xy")) {
      if (const auto point = parse_point(child)) {
        points.push_back(*point);
      }
    }
  }
  return points;
}
std::vector<double> parse_color(const SExprNode& list) {
  std::vector<double> color;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (const auto value = number_value(list, index)) {
      color.push_back(*value);
    }
  }
  return color;
}
StrokeStyle parse_stroke(const SExprNode& list) {
  StrokeStyle stroke;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "width")) {
      stroke.width = number_value(child, 1);
    } else if (list_has_head(child, "type")) {
      stroke.type = atom_value(child, 1);
    } else if (list_has_head(child, "color")) {
      stroke.color = parse_color(child);
    }
  }
  stroke.unknown_entries = collect_unknown_entries(list, {"width", "type", "color"});
  return stroke;
}
FillStyle parse_fill(const SExprNode& list) {
  FillStyle fill;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "type")) {
      fill.type = atom_value(child, 1);
    } else if (list_has_head(child, "color")) {
      fill.color = parse_color(child);
    }
  }
  fill.unknown_entries = collect_unknown_entries(list, {"type", "color"});
  return fill;
}
TextEffects::Font parse_font(const SExprNode& list) {
  TextEffects::Font font;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "size")) {
      font.size = parse_point(child);
    } else if (list_has_head(child, "bold")) {
      font.bold = boolean_atom_value(child, 1);
    } else if (list_has_head(child, "italic")) {
      font.italic = boolean_atom_value(child, 1);
    } else if (list_has_head(child, "face")) {
      font.face = atom_value(child, 1);
    }
  }
  return font;
}
TextEffects parse_text_effects(const SExprNode& list) {
  TextEffects effects;
  effects.hidden = optional_boolean_or_flag_child(list, "hide");
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "font")) {
      effects.font = parse_font(child);
    } else if (list_has_head(child, "justify")) {
      for (std::size_t item = 1; item < child.items.size(); ++item) {
        if (const auto value = atom_value(child, item)) {
          effects.justify.push_back(*value);
        }
      }
    } else if (list_has_head(child, "hide")) {
      effects.hidden = boolean_atom_value(child, 1).value_or(effects.hidden.value_or(true));
    }
  }
  effects.unknown_entries = collect_unknown_entries(list, {"font", "justify", "hide"});
  return effects;
}
PinDisplayOptions parse_pin_display_options(const SExprNode& list) {
  PinDisplayOptions options;
  options.hidden = optional_boolean_or_flag_child(list, "hide");
  if (const auto* offset = first_child_list(list, "offset")) {
    options.offset = number_value(*offset, 1);
  }
  options.unknown_entries = collect_unknown_entries(list, {"hide", "offset"});
  return options;
}
SymbolGraphicAst parse_graphic(const SExprNode& list) {
  SymbolGraphicAst graphic;
  graphic.kind = list_head(list);
  graphic.source = source_ref(list);
  graphic.unknown_entries = collect_unknown_entries(
      list, {"start", "end", "pts", "center", "radius", "mid", "stroke", "fill", "at", "effects"});
  if (const auto* stroke = first_child_list(list, "stroke")) {
    graphic.stroke = parse_stroke(*stroke);
  }
  if (const auto* fill = first_child_list(list, "fill")) {
    graphic.fill = parse_fill(*fill);
  }
  if (const auto* effects = first_child_list(list, "effects")) {
    graphic.effects = parse_text_effects(*effects);
  }

  if (graphic.kind == "rectangle") {
    if (const auto* start = first_child_list(list, "start")) graphic.start = parse_point(*start);
    if (const auto* end = first_child_list(list, "end")) graphic.end = parse_point(*end);
  } else if (graphic.kind == "polyline" || graphic.kind == "bezier") {
    if (const auto* pts = first_child_list(list, "pts")) graphic.points = parse_pts(*pts);
  } else if (graphic.kind == "circle") {
    if (const auto* center = first_child_list(list, "center")) graphic.center = parse_point(*center);
    if (const auto* radius = first_child_list(list, "radius")) graphic.radius = number_value(*radius, 1);
  } else if (graphic.kind == "arc") {
    if (const auto* start = first_child_list(list, "start")) graphic.start = parse_point(*start);
    if (const auto* mid = first_child_list(list, "mid")) graphic.mid = parse_point(*mid);
    if (const auto* end = first_child_list(list, "end")) graphic.end = parse_point(*end);
  } else if (graphic.kind == "text") {
    graphic.value = atom_value(list, 1).value_or("");
    if (const auto* at = first_child_list(list, "at")) graphic.at = parse_at(*at);
  } else {
    // 图元类型不是普通未知字段，而是 exporter 当前无法建模的核心绘图语义；继续导出会让 PC 侧以为
    // 图形完整保留，因此在解析阶段直接阻断。
    throw SExprParseError("Unsupported symbol graphic item", list.span.start);
  }
  return graphic;
}
SymbolPinAst parse_pin(const SExprNode& list) {
  auto electrical_type = atom_value(list, 1);
  auto graphic_style = atom_value(list, 2);
  if (!electrical_type || !graphic_style) {
    throw SExprParseError("KiCad pin requires electrical type and graphical style", list.span.start);
  }
  SymbolPinAst pin;
  pin.electrical_type = *electrical_type;
  pin.graphic_style = *graphic_style;
  pin.source = source_ref(list);
  pin.hidden = optional_boolean_or_flag_child(list, "hide");
  if (const auto* at = first_child_list(list, "at")) pin.at = parse_at(*at);
  if (const auto* length = first_child_list(list, "length")) pin.length = number_value(*length, 1);
  if (const auto* name = first_child_list(list, "name")) {
    pin.name = atom_value(*name, 1).value_or("");
    if (const auto* effects = first_child_list(*name, "effects")) pin.name_effects = parse_text_effects(*effects);
  }
  if (const auto* number = first_child_list(list, "number")) {
    pin.number = atom_value(*number, 1).value_or("");
    if (const auto* effects = first_child_list(*number, "effects")) pin.number_effects = parse_text_effects(*effects);
  }
  pin.unknown_entries = collect_unknown_entries(list, {"at", "length", "hide", "name", "number"});
  return pin;
}
SymbolPropertyAst parse_property(const SExprNode& list) {
  auto key = atom_value(list, 1);
  auto value = atom_value(list, 2);
  if (!key || !value) {
    throw SExprParseError("KiCad property requires key and value", list.span.start);
  }
  SymbolPropertyAst property;
  property.key = *key;
  property.value = *value;
  property.source = source_ref(list);
  property.show_name = optional_boolean_child(list, "show_name");
  property.do_not_autoplace = optional_boolean_child(list, "do_not_autoplace");
  property.hidden = optional_boolean_or_flag_child(list, "hide");
  if (const auto* at = first_child_list(list, "at")) property.at = parse_at(*at);
  if (const auto* effects = first_child_list(list, "effects")) property.effects = parse_text_effects(*effects);
  property.unknown_entries = collect_unknown_entries(list, {"at", "show_name", "do_not_autoplace", "hide", "effects"});
  return property;
}
bool is_graphic_head(std::string_view head) {
  return head == "rectangle" || head == "polyline" || head == "circle" || head == "arc" ||
         head == "bezier" || head == "text";
}
SymbolUnitAst parse_symbol_unit(const SExprNode& list) {
  auto name = atom_value(list, 1);
  if (!name) {
    throw SExprParseError("KiCad nested symbol is missing a name", list.span.start);
  }
  SymbolUnitAst unit;
  unit.name = *name;
  unit.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    const auto head = list_head(child);
    if (is_graphic_head(head)) {
      unit.graphics.push_back(parse_graphic(child));
    } else if (head == "pin") {
      unit.pins.push_back(parse_pin(child));
    }
  }
  unit.unknown_entries = collect_unknown_entries(list, {"rectangle", "polyline", "circle", "arc", "bezier", "text", "pin"});
  return unit;
}
SymbolAst parse_symbol(const SExprNode& list) {
  auto name = atom_value(list, 1);
  if (!name) {
    throw SExprParseError("KiCad symbol is missing a name", list.span.start);
  }
  SymbolAst symbol;
  symbol.name = *name;
  symbol.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    const auto head = list_head(child);
    if (head == "pin_names") symbol.pin_names = parse_pin_display_options(child);
    else if (head == "pin_numbers") symbol.pin_numbers = parse_pin_display_options(child);
    else if (head == "exclude_from_sim") symbol.exclude_from_sim = boolean_atom_value(child, 1);
    else if (head == "in_bom") symbol.in_bom = boolean_atom_value(child, 1);
    else if (head == "on_board") symbol.on_board = boolean_atom_value(child, 1);
    else if (head == "in_pos_files") symbol.in_pos_files = boolean_atom_value(child, 1);
    else if (head == "duplicate_pin_numbers_are_jumpers") symbol.duplicate_pin_numbers_are_jumpers = boolean_atom_value(child, 1);
    else if (head == "embedded_fonts") symbol.embedded_fonts = boolean_atom_value(child, 1);
    else if (head == "extends") symbol.extends_name = atom_value(child, 1);
    else if (head == "property") symbol.properties.push_back(parse_property(child));
    else if (head == "symbol") symbol.units.push_back(parse_symbol_unit(child));
    else if (is_graphic_head(head)) symbol.graphics.push_back(parse_graphic(child));
    else if (head == "pin") symbol.pins.push_back(parse_pin(child));
  }
  symbol.unknown_entries = collect_unknown_entries(
      list, {"pin_names", "pin_numbers", "exclude_from_sim", "in_bom", "on_board", "in_pos_files",
             "duplicate_pin_numbers_are_jumpers", "property", "symbol", "embedded_fonts", "extends",
             "rectangle", "polyline", "circle", "arc", "bezier", "text", "pin"});
  return symbol;
}
}  // namespace
SymbolLibraryAst parse_symbol_library(const SExprDocument& document) {
  if (document.expressions.size() != 1U || !document.expressions.front().is_list()) {
    throw SExprParseError("Symbol library must contain one root list");
  }
  const auto& root = document.expressions.front();
  const auto root_token = list_head(root);
  if (root_token != "kicad_symbol_lib" && root_token != "gsch_symbol_lib") {
    throw SExprParseError("Root list must be a symbol library", root.span.start);
  }
  SymbolLibraryAst library;
  library.root_token = root_token;
  library.format_id = root_token == "gsch_symbol_lib" ? "gsch-symbol-lib" : "kicad-symbol-lib";
  // root.source_text 是原格式回写的关键；只在根节点保存完整文本，子节点通过 span 和 unknown CST
  // 定位，避免每个节点都复制整份源文件。
  library.source = source_ref(root);
  for (std::size_t index = 1; index < root.items.size(); ++index) {
    const auto& child = root.items[index];
    const auto head = list_head(child);
    if (head == "version") {
      library.version = number_value(child, 1);
    } else if (head == "generator") {
      library.generator = atom_value(child, 1);
    } else if (head == "generator_version") {
      library.generator_version = atom_value(child, 1);
    } else if (head == "kicad_interop_lossless") {
      library.lossless_source = parse_lossless_source(child);
    } else if (head == "symbol") {
      library.symbols.push_back(parse_symbol(child));
    }
  }
  library.unknown_entries = collect_unknown_entries(
      root, {"version", "generator", "generator_version", "kicad_interop_lossless", "symbol"});
  return library;
}
}  // namespace kicad_interop
