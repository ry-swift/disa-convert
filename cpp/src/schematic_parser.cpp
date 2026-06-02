#include "kicad_interop/schematic.hpp"

#include <initializer_list>
#include <stdexcept>
#include <string_view>

namespace kicad_interop {
namespace {
// schematic parser 复用 symbol.hpp 的通用几何、文本样式和 unknown entry 结构，但只解释当前导出矩阵
// 已覆盖的原理图节点。未知 list 继续进入 unknown_entries，至少能被 source-preserving 路径保留下来。
bool list_has_head(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().is_atom() &&
         node.items.front().value == head;
}
std::string list_head(const SExprNode& list) {
  return list.is_list() && !list.items.empty() && list.items.front().is_atom() ? list.items.front().value : "";
}
const SExprNode* atom_at(const SExprNode& list, std::size_t index) {
  return list.is_list() && index < list.items.size() && list.items[index].is_atom() ? &list.items[index] : nullptr;
}
std::optional<std::string> atom_value(const SExprNode& list, std::size_t index) {
  const auto* atom = atom_at(list, index);
  return atom ? std::optional<std::string>(atom->value) : std::nullopt;
}
std::optional<double> number_value(const SExprNode& list, std::size_t index) {
  const auto value = atom_value(list, index);
  if (!value) return std::nullopt;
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
  if (value == "yes") return true;
  if (value == "no") return false;
  return std::nullopt;
}
const SExprNode* first_child_list(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) return nullptr;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], head)) return &list.items[index];
  }
  return nullptr;
}
std::optional<bool> boolean_child_value(const SExprNode& list, std::string_view head) {
  const auto* child = first_child_list(list, head);
  return child ? boolean_atom_value(*child, 1) : std::nullopt;
}
bool is_known(std::string_view head, std::initializer_list<std::string_view> known) {
  for (const auto item : known) {
    if (item == head) return true;
  }
  return false;
}
std::vector<UnknownKiCadEntry> collect_unknown_entries(
    const SExprNode& list,
    std::initializer_list<std::string_view> known) {
  std::vector<UnknownKiCadEntry> entries;
  if (!list.is_list()) return entries;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    const auto head = list_head(child);
    if (child.is_list() && !head.empty() && !is_known(head, known)) entries.push_back({head, child});
  }
  return entries;
}
SchematicSourceRef source_ref(const SExprNode& list) {
  return {.span = list.span, .source_text = list.source_text};
}
SymbolSourceRef symbol_source_ref(const SExprNode& list) {
  return {.span = list.span, .source_text = list.source_text};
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
    if (list_has_head(list.items[index], "xy")) {
      if (const auto point = parse_point(list.items[index])) points.push_back(*point);
    }
  }
  return points;
}
std::vector<double> parse_color_values(const SExprNode& list) {
  std::vector<double> values;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (const auto value = number_value(list, index)) values.push_back(*value);
  }
  return values;
}
StrokeStyle parse_stroke(const SExprNode& list) {
  StrokeStyle stroke;
  if (const auto* width = first_child_list(list, "width")) stroke.width = number_value(*width, 1);
  if (const auto* type = first_child_list(list, "type")) stroke.type = atom_value(*type, 1);
  if (const auto* color = first_child_list(list, "color")) stroke.color = parse_color_values(*color);
  stroke.unknown_entries = collect_unknown_entries(list, {"width", "type", "color"});
  return stroke;
}
FillStyle parse_fill(const SExprNode& list) {
  FillStyle fill;
  if (const auto* type = first_child_list(list, "type")) fill.type = atom_value(*type, 1);
  if (const auto* color = first_child_list(list, "color")) fill.color = parse_color_values(*color);
  fill.unknown_entries = collect_unknown_entries(list, {"type", "color"});
  return fill;
}
TextEffects::Font parse_font(const SExprNode& list) {
  TextEffects::Font font;
  if (const auto* size = first_child_list(list, "size")) font.size = parse_point(*size);
  if (const auto* bold = first_child_list(list, "bold")) font.bold = boolean_atom_value(*bold, 1);
  if (const auto* italic = first_child_list(list, "italic")) font.italic = boolean_atom_value(*italic, 1);
  if (const auto* face = first_child_list(list, "face")) font.face = atom_value(*face, 1);
  return font;
}
TextEffects parse_text_effects(const SExprNode& list) {
  TextEffects effects;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "font")) effects.font = parse_font(child);
    else if (list_has_head(child, "justify")) {
      for (std::size_t item = 1; item < child.items.size(); ++item) {
        if (const auto value = atom_value(child, item)) effects.justify.push_back(*value);
      }
    } else if (list_has_head(child, "hide")) {
      effects.hidden = boolean_atom_value(child, 1).value_or(true);
    }
  }
  effects.unknown_entries = collect_unknown_entries(list, {"font", "justify", "hide"});
  return effects;
}
SymbolPropertyAst parse_property(const SExprNode& list) {
  auto key = atom_value(list, 1);
  auto value = atom_value(list, 2);
  if (!key || !value) throw SExprParseError("KiCad property requires key and value", list.span.start);
  SymbolPropertyAst property;
  property.key = *key;
  property.value = *value;
  property.source = symbol_source_ref(list);
  property.show_name = boolean_child_value(list, "show_name");
  property.do_not_autoplace = boolean_child_value(list, "do_not_autoplace");
  property.hidden = boolean_child_value(list, "hide");
  if (const auto* at = first_child_list(list, "at")) property.at = parse_at(*at);
  if (const auto* effects = first_child_list(list, "effects")) property.effects = parse_text_effects(*effects);
  property.unknown_entries = collect_unknown_entries(list, {"at", "show_name", "do_not_autoplace", "hide", "effects"});
  return property;
}
std::optional<std::string> parse_uuid(const SExprNode& list) {
  if (const auto* uuid = first_child_list(list, "uuid")) return atom_value(*uuid, 1);
  return std::nullopt;
}
SchematicWireAst parse_polyline(const SExprNode& list) {
  SchematicWireAst node;
  node.source = source_ref(list);
  node.uuid = parse_uuid(list);
  if (const auto* pts = first_child_list(list, "pts")) node.points = parse_pts(*pts);
  if (const auto* stroke = first_child_list(list, "stroke")) node.stroke = parse_stroke(*stroke);
  node.unknown_entries = collect_unknown_entries(list, {"pts", "stroke", "uuid"});
  return node;
}
SchematicBusEntryAst parse_bus_entry(const SExprNode& list) {
  SchematicBusEntryAst entry;
  entry.source = source_ref(list);
  entry.uuid = parse_uuid(list);
  if (const auto* at = first_child_list(list, "at")) entry.at = parse_at(*at);
  if (const auto* size = first_child_list(list, "size")) entry.size = parse_point(*size);
  if (const auto* stroke = first_child_list(list, "stroke")) entry.stroke = parse_stroke(*stroke);
  entry.unknown_entries = collect_unknown_entries(list, {"at", "size", "stroke", "uuid"});
  return entry;
}
SchematicJunctionAst parse_junction(const SExprNode& list) {
  SchematicJunctionAst node;
  node.source = source_ref(list);
  node.uuid = parse_uuid(list);
  if (const auto* at = first_child_list(list, "at")) node.at = parse_at(*at);
  if (const auto* diameter = first_child_list(list, "diameter")) node.diameter = number_value(*diameter, 1);
  if (const auto* color = first_child_list(list, "color")) node.color = parse_color_values(*color);
  node.unknown_entries = collect_unknown_entries(list, {"at", "diameter", "color", "uuid"});
  return node;
}
SchematicNoConnectAst parse_no_connect(const SExprNode& list) {
  SchematicNoConnectAst node;
  node.source = source_ref(list);
  node.uuid = parse_uuid(list);
  if (const auto* at = first_child_list(list, "at")) node.at = parse_at(*at);
  node.unknown_entries = collect_unknown_entries(list, {"at", "uuid"});
  return node;
}
SchematicLabelAst parse_label_base(const SExprNode& list, std::initializer_list<std::string_view> known) {
  SchematicLabelAst label;
  label.text = atom_value(list, 1).value_or("");
  label.source = source_ref(list);
  label.uuid = parse_uuid(list);
  label.fields_autoplaced = boolean_child_value(list, "fields_autoplaced");
  if (const auto* at = first_child_list(list, "at")) label.at = parse_at(*at);
  if (const auto* effects = first_child_list(list, "effects")) label.effects = parse_text_effects(*effects);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "property")) label.properties.push_back(parse_property(list.items[index]));
  }
  label.unknown_entries = collect_unknown_entries(list, known);
  return label;
}
SchematicGlobalLabelAst parse_global_label(const SExprNode& list) {
  SchematicGlobalLabelAst label;
  static_cast<SchematicLabelAst&>(label) =
      parse_label_base(list, {"at", "fields_autoplaced", "effects", "property", "uuid", "shape"});
  if (const auto* shape = first_child_list(list, "shape")) label.shape = atom_value(*shape, 1);
  return label;
}
SchematicHierarchicalLabelAst parse_hierarchical_label(const SExprNode& list) {
  SchematicHierarchicalLabelAst label;
  static_cast<SchematicLabelAst&>(label) =
      parse_label_base(list, {"at", "fields_autoplaced", "effects", "property", "uuid", "shape"});
  if (const auto* shape = first_child_list(list, "shape")) label.shape = atom_value(*shape, 1);
  return label;
}
SchematicSheetPathInstanceAst parse_sheet_path_instance(const SExprNode& list) {
  SchematicSheetPathInstanceAst path;
  path.path = atom_value(list, 1).value_or("");
  path.source = source_ref(list);
  if (const auto* page = first_child_list(list, "page")) path.page = atom_value(*page, 1);
  path.unknown_entries = collect_unknown_entries(list, {"page"});
  return path;
}
SchematicSheetProjectInstanceAst parse_sheet_project_instance(const SExprNode& list) {
  SchematicSheetProjectInstanceAst project;
  project.name = atom_value(list, 1).value_or("");
  project.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "path")) project.paths.push_back(parse_sheet_path_instance(list.items[index]));
  }
  project.unknown_entries = collect_unknown_entries(list, {"path"});
  return project;
}
SchematicSheetInstancesAst parse_sheet_instances(const SExprNode& list) {
  SchematicSheetInstancesAst instances;
  instances.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    const auto& child = list.items[index];
    if (list_has_head(child, "path")) instances.paths.push_back(parse_sheet_path_instance(child));
    else if (list_has_head(child, "project")) instances.projects.push_back(parse_sheet_project_instance(child));
  }
  instances.unknown_entries = collect_unknown_entries(list, {"path", "project"});
  return instances;
}
SchematicSheetPinAst parse_sheet_pin(const SExprNode& list) {
  SchematicSheetPinAst pin;
  pin.name = atom_value(list, 1).value_or("");
  pin.electrical_type = atom_value(list, 2).value_or("");
  pin.source = source_ref(list);
  pin.uuid = parse_uuid(list);
  if (const auto* at = first_child_list(list, "at")) pin.at = parse_at(*at);
  if (const auto* effects = first_child_list(list, "effects")) pin.effects = parse_text_effects(*effects);
  pin.unknown_entries = collect_unknown_entries(list, {"at", "effects", "uuid"});
  return pin;
}
SchematicSheetAst parse_sheet(const SExprNode& list) {
  SchematicSheetAst sheet;
  sheet.source = source_ref(list);
  sheet.uuid = parse_uuid(list);
  sheet.fields_autoplaced = boolean_child_value(list, "fields_autoplaced");
  if (const auto* at = first_child_list(list, "at")) sheet.at = parse_at(*at);
  if (const auto* size = first_child_list(list, "size")) sheet.size = parse_point(*size);
  if (const auto* stroke = first_child_list(list, "stroke")) sheet.stroke = parse_stroke(*stroke);
  if (const auto* fill = first_child_list(list, "fill")) sheet.fill = parse_fill(*fill);
  if (const auto* instances = first_child_list(list, "instances")) sheet.instances = parse_sheet_instances(*instances);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "property")) sheet.properties.push_back(parse_property(list.items[index]));
    else if (list_has_head(list.items[index], "pin")) sheet.pins.push_back(parse_sheet_pin(list.items[index]));
  }
  sheet.unknown_entries = collect_unknown_entries(list, {"at", "size", "fields_autoplaced", "stroke", "fill", "uuid", "property", "pin", "instances"});
  return sheet;
}
SchematicSymbolPinAst parse_symbol_pin(const SExprNode& list) {
  auto number = atom_value(list, 1);
  if (!number) throw SExprParseError("Schematic symbol pin is missing number", list.span.start);
  SchematicSymbolPinAst pin;
  pin.number = *number;
  pin.source = source_ref(list);
  pin.uuid = parse_uuid(list);
  pin.unknown_entries = collect_unknown_entries(list, {"uuid"});
  return pin;
}
SchematicPathInstanceAst parse_path_instance(const SExprNode& list) {
  SchematicPathInstanceAst path;
  path.path = atom_value(list, 1).value_or("");
  path.source = source_ref(list);
  if (const auto* reference = first_child_list(list, "reference")) path.reference = atom_value(*reference, 1);
  if (const auto* unit = first_child_list(list, "unit")) path.unit = number_value(*unit, 1);
  path.unknown_entries = collect_unknown_entries(list, {"reference", "unit"});
  return path;
}
SchematicProjectInstanceAst parse_project_instance(const SExprNode& list) {
  SchematicProjectInstanceAst project;
  project.name = atom_value(list, 1).value_or("");
  project.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "path")) project.paths.push_back(parse_path_instance(list.items[index]));
  }
  project.unknown_entries = collect_unknown_entries(list, {"path"});
  return project;
}
SchematicInstancesAst parse_instances(const SExprNode& list) {
  SchematicInstancesAst instances;
  instances.source = source_ref(list);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "project")) instances.projects.push_back(parse_project_instance(list.items[index]));
  }
  instances.unknown_entries = collect_unknown_entries(list, {"project"});
  return instances;
}
SchematicSymbolInstanceAst parse_symbol_instance(const SExprNode& list) {
  const auto* lib_id_list = first_child_list(list, "lib_id");
  const auto lib_id = lib_id_list ? atom_value(*lib_id_list, 1) : std::nullopt;
  if (!lib_id) throw SExprParseError("Schematic symbol instance is missing lib_id", list.span.start);
  SchematicSymbolInstanceAst symbol;
  symbol.lib_id = *lib_id;
  symbol.source = source_ref(list);
  symbol.uuid = parse_uuid(list);
  symbol.unit = first_child_list(list, "unit") ? number_value(*first_child_list(list, "unit"), 1) : std::nullopt;
  symbol.body_style = first_child_list(list, "body_style") ? number_value(*first_child_list(list, "body_style"), 1) : std::nullopt;
  symbol.exclude_from_sim = boolean_child_value(list, "exclude_from_sim");
  symbol.in_bom = boolean_child_value(list, "in_bom");
  symbol.on_board = boolean_child_value(list, "on_board");
  symbol.in_pos_files = boolean_child_value(list, "in_pos_files");
  symbol.dnp = boolean_child_value(list, "dnp");
  symbol.fields_autoplaced = boolean_child_value(list, "fields_autoplaced");
  if (const auto* at = first_child_list(list, "at")) symbol.at = parse_at(*at);
  if (const auto* instances = first_child_list(list, "instances")) symbol.instances = parse_instances(*instances);
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "property")) symbol.properties.push_back(parse_property(list.items[index]));
    else if (list_has_head(list.items[index], "pin")) symbol.pins.push_back(parse_symbol_pin(list.items[index]));
  }
  symbol.unknown_entries = collect_unknown_entries(list, {"lib_id", "at", "unit", "body_style", "exclude_from_sim", "in_bom", "on_board", "in_pos_files", "dnp", "fields_autoplaced", "uuid", "property", "pin", "instances"});
  return symbol;
}
SchematicLibrarySymbolsAst parse_lib_symbols(const SExprNode& list) {
  SchematicLibrarySymbolsAst lib;
  lib.source = source_ref(list);
  SExprNode root;
  root.kind = SExprNodeKind::List;
  root.span = list.span;
  root.source_text = list.source_text;
  // KiCad schematic 的 lib_symbols 内部没有 kicad_symbol_lib 根。这里临时包一层 root 复用符号库 parser，
  // 避免嵌入符号和独立符号库维护两套会逐渐分叉的字段规则。
  root.items.push_back(SExprNode{.kind = SExprNodeKind::Atom, .atom_type = SExprAtomType::Symbol, .value = "kicad_symbol_lib"});
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], "symbol")) root.items.push_back(list.items[index]);
  }
  lib.symbols = parse_symbol_library(SExprDocument{.expressions = {root}, .source = list.source_text}).symbols;
  lib.unknown_entries = collect_unknown_entries(list, {"symbol"});
  return lib;
}
}  // namespace

KicadSchematicAst parse_kicad_schematic(const SExprDocument& document) {
  if (document.expressions.size() != 1U || !document.expressions.front().is_list()) {
    throw SExprParseError("Schematic must contain one root list");
  }
  const auto& root = document.expressions.front();
  if (list_head(root) != "kicad_sch") throw SExprParseError("Root list must be kicad_sch", root.span.start);

  KicadSchematicAst schematic;
  schematic.root_token = "kicad_sch";
  schematic.format_id = "kicad-schematic";
  schematic.source = source_ref(root);
  // exporter 优先复用 source_text 进行原文回写；source_node 是缺少完整原文时的兜底 CST，不应被当作
  // 新的领域语义扩展入口。
  schematic.source_node = root;
  for (std::size_t index = 1; index < root.items.size(); ++index) {
    const auto& child = root.items[index];
    const auto head = list_head(child);
    if (head == "version") schematic.version = number_value(child, 1);
    else if (head == "generator") schematic.generator = atom_value(child, 1);
    else if (head == "generator_version") schematic.generator_version = atom_value(child, 1);
    else if (head == "uuid") schematic.uuid = atom_value(child, 1);
    else if (head == "paper") schematic.paper = atom_value(child, 1);
    else if (head == "embedded_fonts") schematic.embedded_fonts = boolean_atom_value(child, 1);
    else if (head == "lib_symbols") schematic.lib_symbols = parse_lib_symbols(child);
    else if (head == "symbol") schematic.symbols.push_back(parse_symbol_instance(child));
    else if (head == "wire") schematic.wires.push_back(parse_polyline(child));
    else if (head == "bus") schematic.buses.push_back(parse_polyline(child));
    else if (head == "bus_entry") schematic.bus_entries.push_back(parse_bus_entry(child));
    else if (head == "junction") schematic.junctions.push_back(parse_junction(child));
    else if (head == "no_connect") schematic.no_connects.push_back(parse_no_connect(child));
    else if (head == "label") schematic.labels.push_back(parse_label_base(child, {"at", "fields_autoplaced", "effects", "property", "uuid"}));
    else if (head == "global_label") schematic.global_labels.push_back(parse_global_label(child));
    else if (head == "hierarchical_label") schematic.hierarchical_labels.push_back(parse_hierarchical_label(child));
    else if (head == "sheet") schematic.sheets.push_back(parse_sheet(child));
    else if (head == "sheet_instances") schematic.sheet_instances = parse_sheet_instances(child);
  }
  schematic.unknown_entries = collect_unknown_entries(root, {"version", "generator", "generator_version", "uuid", "paper", "lib_symbols", "symbol", "wire", "bus", "bus_entry", "junction", "no_connect", "label", "global_label", "hierarchical_label", "sheet", "sheet_instances", "embedded_fonts"});
  return schematic;
}

}  // namespace kicad_interop
