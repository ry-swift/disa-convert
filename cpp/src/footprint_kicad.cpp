#include "kicad_interop/footprint.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace kicad_interop {
namespace {

bool list_has_head(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().is_atom() &&
         node.items.front().value == head;
}

std::string list_head(const SExprNode& list) {
  return list.is_list() && !list.items.empty() && list.items.front().is_atom() ? list.items.front().value : "";
}

std::optional<std::string> atom_value(const SExprNode& list, std::size_t index) {
  if (!list.is_list() || index >= list.items.size() || !list.items[index].is_atom()) return std::nullopt;
  return list.items[index].value;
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

const SExprNode* first_child_list(const SExprNode& list, std::string_view head) {
  if (!list.is_list()) return nullptr;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list_has_head(list.items[index], head)) return &list.items[index];
  }
  return nullptr;
}

std::optional<KicadPoint> parse_point(const SExprNode& list) {
  const auto x = number_value(list, 1);
  const auto y = number_value(list, 2);
  return x && y ? std::optional<KicadPoint>({.x = *x, .y = *y}) : std::nullopt;
}

KicadAt parse_at(const SExprNode& list) {
  const auto point = parse_point(list).value_or(KicadPoint{});
  return {.x = point.x, .y = point.y, .rotation = number_value(list, 3).value_or(0.0)};
}

std::vector<std::string> parse_layers(const SExprNode& list) {
  std::vector<std::string> layers;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list.items[index].is_atom()) layers.push_back(list.items[index].value);
  }
  return layers;
}

double parse_font_size(const SExprNode& text) {
  const auto* effects = first_child_list(text, "effects");
  const auto* font = effects ? first_child_list(*effects, "font") : nullptr;
  const auto* size = font ? first_child_list(*font, "size") : nullptr;
  return size ? number_value(*size, 1).value_or(1.0) : 1.0;
}

bool parse_hidden(const SExprNode& text) {
  const auto* effects = first_child_list(text, "effects");
  if (!effects) return false;
  for (std::size_t index = 1; index < effects->items.size(); ++index) {
    if (effects->items[index].is_atom() && effects->items[index].value == "hide") return true;
  }
  return false;
}

FootprintTextIR parse_fp_text(const SExprNode& list, std::size_t index) {
  FootprintTextIR text;
  text.id = "text-" + std::to_string(index);
  text.kind = atom_value(list, 1).value_or("user");
  text.value = atom_value(list, 2).value_or("");
  if (const auto* at = first_child_list(list, "at")) text.at = parse_at(*at);
  if (const auto* layer = first_child_list(list, "layer")) text.layer = atom_value(*layer, 1).value_or("");
  text.font_size = parse_font_size(list);
  text.hidden = parse_hidden(list);
  return text;
}

FootprintPropertyIR parse_property(const SExprNode& list) {
  return {.key = atom_value(list, 1).value_or(""), .value = atom_value(list, 2).value_or("")};
}

FootprintPadIR parse_pad(const SExprNode& list, std::size_t index) {
  FootprintPadIR pad;
  pad.id = "pad-" + std::to_string(index);
  pad.number = atom_value(list, 1).value_or("");
  pad.shape = atom_value(list, 3).value_or("rect");
  if (const auto* at = first_child_list(list, "at")) pad.at = parse_at(*at);
  if (const auto* size = first_child_list(list, "size")) pad.size = parse_point(*size).value_or(KicadPoint{});
  if (const auto* layers = first_child_list(list, "layers")) pad.layers = parse_layers(*layers);
  return pad;
}

FootprintLineIR parse_line(const SExprNode& list, std::size_t index) {
  FootprintLineIR line;
  line.id = "line-" + std::to_string(index);
  if (const auto* start = first_child_list(list, "start")) line.start = parse_point(*start).value_or(KicadPoint{});
  if (const auto* end = first_child_list(list, "end")) line.end = parse_point(*end).value_or(KicadPoint{});
  if (const auto* layer = first_child_list(list, "layer")) line.layer = atom_value(*layer, 1).value_or("");
  if (const auto* stroke = first_child_list(list, "stroke")) {
    if (const auto* width = first_child_list(*stroke, "width")) line.width = number_value(*width, 1).value_or(0.0);
  }
  return line;
}

SExprNode atom(std::string value, SExprAtomType type = SExprAtomType::Symbol) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = type;
  node.value = std::move(value);
  node.raw = node.atom_type == SExprAtomType::String ? "" : node.value;
  return node;
}

SExprNode symbol_atom(std::string value) { return atom(std::move(value)); }
SExprNode string_atom(std::string value) { return atom(std::move(value), SExprAtomType::String); }
SExprNode number_atom(double value) { return atom(format_s_expr_decimal(value), SExprAtomType::Number); }

SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}

void add_at(std::vector<SExprNode>& items, const KicadAt& at) {
  items.push_back(list({symbol_atom("at"), number_atom(at.x), number_atom(at.y), number_atom(at.rotation)}));
}

void add_effects(std::vector<SExprNode>& items, double font_size, bool hidden) {
  std::vector<SExprNode> effects{
      symbol_atom("effects"),
      list({symbol_atom("font"), list({symbol_atom("size"), number_atom(font_size), number_atom(font_size)})})};
  if (hidden) effects.push_back(symbol_atom("hide"));
  items.push_back(list(std::move(effects)));
}

SExprNode text_to_list(std::string kind, std::string value, std::string layer, KicadAt at, double font_size,
                       bool hidden) {
  std::vector<SExprNode> items{symbol_atom("fp_text"), symbol_atom(std::move(kind)), string_atom(std::move(value))};
  add_at(items, at);
  items.push_back(list({symbol_atom("layer"), string_atom(std::move(layer))}));
  add_effects(items, font_size, hidden);
  return list(std::move(items));
}

SExprNode line_to_list(const FootprintLineIR& line_ir) {
  return list({
      symbol_atom("fp_line"),
      list({symbol_atom("start"), number_atom(line_ir.start.x), number_atom(line_ir.start.y)}),
      list({symbol_atom("end"), number_atom(line_ir.end.x), number_atom(line_ir.end.y)}),
      list({symbol_atom("stroke"), list({symbol_atom("width"), number_atom(line_ir.width)}),
            list({symbol_atom("type"), symbol_atom("solid")})}),
      list({symbol_atom("layer"), string_atom(line_ir.layer)}),
  });
}

SExprNode pad_to_list(const FootprintPadIR& pad) {
  std::vector<SExprNode> layers{symbol_atom("layers")};
  for (const auto& layer_name : pad.layers) layers.push_back(string_atom(layer_name));
  return list({
      symbol_atom("pad"),
      string_atom(pad.number),
      symbol_atom("smd"),
      symbol_atom(pad.shape.empty() ? "rect" : pad.shape),
      list({symbol_atom("at"), number_atom(pad.at.x), number_atom(pad.at.y), number_atom(pad.at.rotation)}),
      list({symbol_atom("size"), number_atom(pad.size.x), number_atom(pad.size.y)}),
      list(std::move(layers)),
  });
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}

}  // namespace

KicadFootprintAst parse_kicad_footprint(const SExprDocument& document) {
  // KiCad `.kicad_mod` 是单根 `(footprint ...)` 文件。parser 只抽取当前导出和验证需要的 fp_text、
  // property、fp_line、pad 子集；完整 CST/source_text 保留在 AST 中，native 导出优先回写原文。
  if (document.expressions.size() != 1U || !document.expressions.front().is_list()) {
    throw SExprParseError("Footprint document must contain one root list");
  }
  const auto& root = document.expressions.front();
  if (list_head(root) != "footprint") throw SExprParseError("Root list must be a KiCad footprint", root.span.start);

  KicadFootprintAst ast;
  ast.root_token = "footprint";
  ast.source_text = root.source_text;
  ast.source_node = root;
  FootprintIR footprint;
  footprint.name = atom_value(root, 1).value_or("footprint");
  footprint.value = footprint.name;
  footprint.reference = "REF**";

  std::size_t pad_index = 0;
  std::size_t line_index = 0;
  std::size_t text_index = 0;
  for (std::size_t index = 2; index < root.items.size(); ++index) {
    const auto& child = root.items[index];
    const auto head = list_head(child);
    if (head == "version") ast.version = number_value(child, 1);
    else if (head == "generator") ast.generator = atom_value(child, 1);
    else if (head == "fp_text") {
      const auto text = parse_fp_text(child, text_index++);
      if (text.kind == "reference") footprint.reference = text.value;
      else if (text.kind == "value") footprint.value = text.value;
      footprint.attributes.push_back({.id = text.id,
                                      .key = text.kind == "reference" ? "Designator" : text.kind,
                                      .value = text.value,
                                      .layer = text.layer,
                                      .text = text,
                                      .value_visible = !text.hidden});
    } else if (head == "property") {
      footprint.properties.push_back(parse_property(child));
    } else if (head == "fp_line") {
      footprint.lines.push_back(parse_line(child, line_index++));
    } else if (head == "pad") {
      footprint.pads.push_back(parse_pad(child, pad_index++));
    }
  }
  ast.ir.footprints.push_back(std::move(footprint));
  return ast;
}

std::string serialize_kicad_footprint_from_ir(const FootprintPackageIR& package, bool trailing_newline) {
  // 从 DFOO/IR 生成 KiCad 时必须显式写出 reference/value、线、焊盘和层列表。第一版只生成 BUSPCI
  // 覆盖的 SMD 矩形 pad；未知 KiCad 原生节点不会从这里伪造，而是由 source-preserving 分支保留。
  const FootprintIR footprint = package.footprints.empty() ? FootprintIR{.name = "footprint"} : package.footprints.front();
  std::vector<SExprNode> root{symbol_atom("footprint"), string_atom(footprint.name.empty() ? "footprint" : footprint.name)};
  root.push_back(list({symbol_atom("version"), number_atom(20240108.0)}));
  root.push_back(list({symbol_atom("generator"), string_atom("kicad_symbol_toolkit_cpp")}));
  FootprintTextIR reference_text;
  FootprintTextIR value_text;
  reference_text.kind = "reference";
  reference_text.value = footprint.reference.empty() ? "REF**" : footprint.reference;
  reference_text.layer = "F.SilkS";
  value_text.kind = "value";
  value_text.value = footprint.value.empty() ? footprint.name : footprint.value;
  value_text.layer = "F.Fab";
  for (const auto& attribute : footprint.attributes) {
    if (attribute.key == "Designator") reference_text = attribute.text;
    else if (attribute.key == "Name" || attribute.key == "value") value_text = attribute.text;
  }
  root.push_back(text_to_list("reference", reference_text.value, reference_text.layer.empty() ? "F.SilkS" : reference_text.layer,
                              reference_text.at, reference_text.font_size, reference_text.hidden));
  root.push_back(text_to_list("value", value_text.value.empty() ? footprint.name : value_text.value,
                              value_text.layer.empty() ? "F.Fab" : value_text.layer, value_text.at,
                              value_text.font_size, value_text.hidden));
  for (const auto& property : footprint.properties) {
    root.push_back(list({symbol_atom("property"), string_atom(property.key), string_atom(property.value)}));
  }
  for (const auto& line : footprint.lines) root.push_back(line_to_list(line));
  for (const auto& pad : footprint.pads) root.push_back(pad_to_list(pad));
  return print_s_expr_document({.expressions = {list(std::move(root))}},
                               {.trailing_newline = trailing_newline, .style = SExprPrintStyle::Kicad});
}

std::string serialize_kicad_footprint(const KicadFootprintAst& ast, const FootprintPackageIR& package,
                                      bool trailing_newline) {
  if (ast.lossless_source && ast.lossless_source->format_id == "kicad-footprint") {
    return apply_trailing_newline_policy(ast.lossless_source->content, trailing_newline);
  }
  if (ast.root_token == "footprint" && !ast.source_text.empty()) {
    return apply_trailing_newline_policy(ast.source_text, trailing_newline);
  }
  return serialize_kicad_footprint_from_ir(package, trailing_newline);
}

}  // namespace kicad_interop
