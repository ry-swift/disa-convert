#include "sexpr_ast_utils.hpp"

#include "kicad_interop/footprint.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <string_view>
#include <sstream>

namespace kicad_interop {
namespace {

using detail::atom_value;
using detail::first_child_list;
using detail::list_head;
using detail::number_value;

std::optional<KicadPoint> parse_point(const SExprNode& list) {
  const auto x = number_value(list, 1);
  const auto y = number_value(list, 2);
  return x && y ? std::optional<KicadPoint>({.x = *x, .y = *y}) : std::nullopt;
}

KicadAt parse_at(const SExprNode& list) {
  const auto point = parse_point(list).value_or(KicadPoint{});
  return {.x = point.x, .y = point.y, .rotation = number_value(list, 3).value_or(0.0)};
}

std::string canonical_layer_name(std::string_view layer) {
  if (layer == "TOP") return "F.Cu";
  if (layer == "BOTTOM") return "B.Cu";
  if (layer == "TopLayer") return "F.Cu";
  if (layer == "BottomLayer") return "B.Cu";
  if (layer == "TopSolderMaskLayer") return "F.Mask";
  if (layer == "BottomSolderMaskLayer") return "B.Mask";
  if (layer == "TopPasteMaskLayer") return "F.Paste";
  if (layer == "BottomPasteMaskLayer") return "B.Paste";
  if (layer == "SILKTOP") return "F.SilkS";
  if (layer == "Silkscreen_Top") return "F.SilkS";
  if (layer == "Silkscreen_Bottom") return "B.SilkS";
  if (layer == "Assembly_Top") return "F.Fab";
  if (layer == "Assembly_Bottom") return "B.Fab";
  if (layer == "DocumentLayer") return "Dwgs.User";
  if (layer == "InnerLayer") return "*.Cu";
  if (layer == "mask_solder_top") return "F.Mask";
  if (layer == "mask_solder_bottom") return "B.Mask";
  if (layer == "mask_past_top") return "F.Paste";
  if (layer == "mask_past_bottom") return "B.Paste";
  return std::string(layer);
}

std::vector<std::string> parse_layers(const SExprNode& list) {
  std::vector<std::string> layers;
  for (std::size_t index = 1; index < list.items.size(); ++index) {
    if (list.items[index].is_atom()) layers.push_back(canonical_layer_name(list.items[index].value));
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

std::optional<std::string> parse_source_stamp(const SExprNode& list) {
  for (const auto key : {"uuid", "tstamp"}) {
    if (const auto* stamp = first_child_list(list, key)) {
      const auto value = atom_value(*stamp, 1);
      if (value && !value->empty()) return value;
    }
  }
  return std::nullopt;
}

FootprintTextIR parse_fp_text(const SExprNode& list, std::size_t index) {
  FootprintTextIR text;
  text.id = "text-" + std::to_string(index);
  text.source_stamp = parse_source_stamp(list);
  text.kind = atom_value(list, 1).value_or("user");
  text.value = atom_value(list, 2).value_or("");
  if (const auto* at = first_child_list(list, "at")) text.at = parse_at(*at);
  if (const auto* layer = first_child_list(list, "layer")) {
    text.layer = canonical_layer_name(atom_value(*layer, 1).value_or(""));
  }
  text.font_size = parse_font_size(list);
  text.hidden = parse_hidden(list);
  return text;
}

FootprintPropertyIR parse_property(const SExprNode& list) {
  return {.key = atom_value(list, 1).value_or(""), .value = atom_value(list, 2).value_or("")};
}

void append_layer(std::vector<std::string>& layers, const std::string& layer) {
  if (!layer.empty() && std::find(layers.begin(), layers.end(), layer) == layers.end()) layers.push_back(layer);
}

std::optional<FootprintPadStackLayerIR> parse_native_pad_shape(const SExprNode& owner,
                                                               std::string layer) {
  const auto* rectangle = first_child_list(owner, "rectangle");
  const auto* circle = first_child_list(owner, "circle");
  const auto* square = first_child_list(owner, "square");
  const auto* oval = first_child_list(owner, "oval");
  const auto* shape_node = rectangle ? rectangle : circle ? circle : square ? square : oval;
  if (!shape_node) return std::nullopt;
  const auto& shape = *shape_node;
  FootprintPadStackLayerIR parsed;
  parsed.layer = std::move(layer);
  parsed.shape = rectangle ? "rect" : circle ? "circle" : square ? "square" : "oval";
  if (!circle) {
    const auto* width = first_child_list(shape, "width");
    const auto* height = first_child_list(shape, "height");
    if (!width || !height) return std::nullopt;
    parsed.size.x = number_value(*width, 1).value_or(0.0) / 1000000.0;
    parsed.size.y = number_value(*height, 1).value_or(0.0) / 1000000.0;
  } else {
    const auto* diameter_node = first_child_list(shape, "diameter");
    if (!diameter_node) return std::nullopt;
    const double diameter = number_value(*diameter_node, 1).value_or(0.0) / 1000000.0;
    parsed.size = {.x = diameter, .y = diameter};
  }
  if (const auto* offset_x = first_child_list(shape, "offsetX")) {
    parsed.offset.x = number_value(*offset_x, 1).value_or(0.0) / 1000000.0;
  }
  if (const auto* offset_y = first_child_list(shape, "offsetY")) {
    parsed.offset.y = -number_value(*offset_y, 1).value_or(0.0) / 1000000.0;
  }
  return parsed;
}

std::string native_design_layer(const SExprNode& layer) {
  const auto* mapped = first_child_list(layer, "mappedname");
  const auto mapped_name = mapped ? atom_value(*mapped, 1).value_or("") : "";
  if (mapped_name == "TOP") return "F.Cu";
  if (mapped_name == "BOTTOM") return "B.Cu";
  if (const auto* number = first_child_list(layer, "layer")) {
    const auto value = number_value(*number, 1).value_or(1.0);
    if (value == 0.0) return "F.Cu";
    if (value == 2.0) return "B.Cu";
  }
  return "*.Cu";
}

FootprintPadStackIR parse_gpadstack(const SExprNode& list) {
  FootprintPadStackIR stack;
  stack.name = atom_value(list, 1).value_or("");
  stack.id = stack.name;
  if (const auto* name = first_child_list(list, "name")) stack.name = atom_value(*name, 1).value_or(stack.name);
  if (const auto* type = first_child_list(list, "type")) stack.type = atom_value(*type, 1).value_or("");
  if (const auto* shape = first_child_list(list, "shape")) stack.shape = atom_value(*shape, 1).value_or("rect");
  if (const auto* size = first_child_list(list, "size")) stack.size = parse_point(*size).value_or(KicadPoint{});
  if (const auto* drill = first_child_list(list, "drill")) stack.drill_diameter = number_value(*drill, 1);
  if (const auto* layers = first_child_list(list, "layers")) stack.layers = parse_layers(*layers);
  for (const auto& child : list.items) {
    const auto head = list_head(child);
    if (head == "design_layer") {
      const auto* regular_pad = first_child_list(child, "regularpad");
      if (!regular_pad) continue;
      if (auto shape = parse_native_pad_shape(*regular_pad, native_design_layer(child))) {
        append_layer(stack.layers, shape->layer);
        stack.layer_shapes.push_back(std::move(*shape));
      }
    } else if (head == "mask_layer") {
      const auto* type = first_child_list(child, "type");
      const auto layer = type ? canonical_layer_name(atom_value(*type, 1).value_or("")) : "";
      if (auto shape = parse_native_pad_shape(child, layer)) {
        append_layer(stack.layers, shape->layer);
        stack.layer_shapes.push_back(std::move(*shape));
      }
    }
  }
  if (!stack.layer_shapes.empty()) {
    const auto primary = std::find_if(stack.layer_shapes.begin(), stack.layer_shapes.end(), [](const auto& layer) {
      return layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu";
    });
    const auto& shape = primary == stack.layer_shapes.end() ? stack.layer_shapes.front() : *primary;
    stack.size = shape.size;
    stack.shape = shape.shape == "square" ? "rect" : shape.shape;
  }
  if (const auto* drill = first_child_list(list, "drill")) {
    if (const auto* size = first_child_list(*drill, "size")) {
      stack.drill_diameter = number_value(*size, 1).value_or(0.0) / 1000000.0;
    }
  }
  return stack;
}

FootprintPadIR parse_pad(const SExprNode& list, std::size_t index) {
  FootprintPadIR pad;
  pad.id = "pad-" + std::to_string(index);
  pad.source_stamp = parse_source_stamp(list);
  std::vector<std::string> atoms;
  for (std::size_t child = 1; child < list.items.size(); ++child) {
    if (list.items[child].is_atom()) atoms.push_back(list.items[child].value);
  }
  if (!atoms.empty()) pad.number = atoms[0];
  if (atoms.size() > 1U) pad.type = atoms[1];
  if (atoms.size() > 2U) pad.shape = atoms[2];
  if (const auto* pad_stack = first_child_list(list, "padstack_name")) {
    pad.pad_stack = atom_value(*pad_stack, 1).value_or("");
  }
  if (const auto* at = first_child_list(list, "at")) pad.at = parse_at(*at);
  if (const auto* size = first_child_list(list, "size")) pad.size = parse_point(*size).value_or(KicadPoint{});
  if (const auto* drill = first_child_list(list, "drill")) pad.drill_diameter = number_value(*drill, 1);
  if (const auto* layers = first_child_list(list, "layers")) pad.layers = parse_layers(*layers);
  return pad;
}

FootprintLineIR parse_line(const SExprNode& list, std::size_t index) {
  FootprintLineIR line;
  line.id = "line-" + std::to_string(index);
  line.source_stamp = parse_source_stamp(list);
  if (const auto* start = first_child_list(list, "start")) line.start = parse_point(*start).value_or(KicadPoint{});
  if (const auto* end = first_child_list(list, "end")) line.end = parse_point(*end).value_or(KicadPoint{});
  if (const auto* layer = first_child_list(list, "layer")) {
    line.layer = canonical_layer_name(atom_value(*layer, 1).value_or(""));
  }
  if (const auto* stroke = first_child_list(list, "stroke")) {
    if (const auto* width = first_child_list(*stroke, "width")) line.width = number_value(*width, 1).value_or(0.0);
  } else if (const auto* width = first_child_list(list, "width")) {
    line.width = number_value(*width, 1).value_or(0.0);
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
  std::vector<SExprNode> items{
      symbol_atom("pad"),
      string_atom(pad.number),
      symbol_atom(pad.type.empty() ? "smd" : pad.type),
      symbol_atom(pad.shape.empty() ? "rect" : pad.shape),
      list({symbol_atom("at"), number_atom(pad.at.x), number_atom(pad.at.y), number_atom(pad.at.rotation)}),
      list({symbol_atom("size"), number_atom(pad.size.x), number_atom(pad.size.y)}),
  };
  if (pad.drill_diameter) items.push_back(list({symbol_atom("drill"), number_atom(*pad.drill_diameter)}));
  items.push_back(list(std::move(layers)));
  return list(std::move(items));
}

std::string gftp_layer_name(std::string_view layer) {
  if (layer == "F.Cu") return "TopLayer";
  if (layer == "B.Cu") return "BottomLayer";
  if (layer == "F.Mask") return "TopSolderMaskLayer";
  if (layer == "B.Mask") return "BottomSolderMaskLayer";
  if (layer == "F.Paste") return "TopPasteMaskLayer";
  if (layer == "B.Paste") return "BottomPasteMaskLayer";
  if (layer == "F.SilkS") return "Silkscreen_Top";
  if (layer == "B.SilkS") return "Silkscreen_Bottom";
  if (layer == "F.Fab") return "Assembly_Top";
  if (layer == "B.Fab") return "Assembly_Bottom";
  if (layer == "Dwgs.User") return "DocumentLayer";
  if (layer == "*.Cu") return "InnerLayer";
  return std::string(layer);
}

std::string gftp_line_layer_name(std::string_view layer) {
  if (layer == "F.SilkS") return "SILKTOP";
  return gftp_layer_name(layer);
}

std::string gftp_line_subclass_layer_name(std::string_view layer) {
  if (layer == "F.SilkS") return "Silkscreen_Top";
  return gftp_layer_name(layer);
}

SExprNode gftp_effects_to_list(double font_size) {
  const double size = font_size > 0.0 ? font_size : 1.0;
  return list({
      symbol_atom("effects"),
      list({
          symbol_atom("font"),
          list({symbol_atom("size"), number_atom(size), number_atom(size)}),
          list({symbol_atom("thickness"), number_atom(0.15)}),
      }),
  });
}

double gftp_y(double value) { return -value; }

bool is_safe_stamp_symbol(std::string_view value) {
  if (value.empty()) return false;
  return std::all_of(value.begin(), value.end(), [](unsigned char ch) {
    return std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.' || ch == ':';
  });
}

std::uint64_t fnv1a64(std::string_view value, std::uint64_t seed) {
  std::uint64_t hash = seed;
  for (const unsigned char ch : value) {
    hash ^= ch;
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::string stable_uuid(std::string_view seed) {
  const auto first = fnv1a64(seed, 14695981039346656037ULL);
  const auto second = fnv1a64(seed, 1099511628211ULL);
  unsigned char bytes[16]{};
  for (int index = 0; index < 8; ++index) {
    bytes[index] = static_cast<unsigned char>((first >> ((7 - index) * 8)) & 0xffU);
    bytes[index + 8] = static_cast<unsigned char>((second >> ((7 - index) * 8)) & 0xffU);
  }
  bytes[6] = static_cast<unsigned char>((bytes[6] & 0x0fU) | 0x50U);
  bytes[8] = static_cast<unsigned char>((bytes[8] & 0x3fU) | 0x80U);

  std::ostringstream out;
  out << std::hex << std::setfill('0');
  for (int index = 0; index < 16; ++index) {
    if (index == 4 || index == 6 || index == 8 || index == 10) out << '-';
    out << std::setw(2) << static_cast<int>(bytes[index]);
  }
  return out.str();
}

SExprNode source_stamp_atom(const std::string& value) {
  return is_safe_stamp_symbol(value) ? symbol_atom(value) : string_atom(value);
}

void append_tstamp(std::vector<SExprNode>& items, const std::optional<std::string>& source_stamp) {
  if (!source_stamp || source_stamp->empty()) return;
  items.push_back(list({symbol_atom("tstamp"), source_stamp_atom(*source_stamp)}));
}

SExprNode gftp_text_to_list(std::string kind, std::string value, const FootprintTextIR& text,
                            int subclass, std::string subclass_name) {
  const std::string layer = text.layer.empty() ? "Silkscreen_Top" : gftp_layer_name(text.layer);
  std::vector<SExprNode> items{
      symbol_atom("fp_text"),
      symbol_atom(std::move(kind)),
      string_atom(std::move(value)),
      list({symbol_atom("at"), number_atom(text.at.x), number_atom(gftp_y(text.at.y)), number_atom(text.at.rotation)}),
      list({symbol_atom("layer"), string_atom(layer)}),
      list({symbol_atom("subclass"), number_atom(static_cast<double>(subclass)), number_atom(197.0)}),
      list({symbol_atom("subclass_des"), string_atom(std::move(subclass_name)), string_atom(layer)}),
      gftp_effects_to_list(text.font_size),
  };
  append_tstamp(items, text.source_stamp);
  return list(std::move(items));
}

SExprNode gftp_property_to_list(const FootprintPropertyIR& property) {
  return list({symbol_atom("property"), string_atom(property.key), string_atom(property.value)});
}

bool is_reference_attribute(std::string_view key) { return key == "Designator"; }

bool is_value_attribute(std::string_view key) { return key == "Name" || key == "value"; }

bool has_property(const FootprintIR& footprint, std::string_view key, std::string_view value) {
  return std::any_of(footprint.properties.begin(), footprint.properties.end(), [&](const auto& property) {
    return property.key == key && property.value == value;
  });
}

SExprNode gftp_line_to_list(const FootprintLineIR& line_ir) {
  const auto layer = gftp_line_layer_name(line_ir.layer);
  const auto subclass_layer = gftp_line_subclass_layer_name(line_ir.layer);
  std::vector<SExprNode> items{
      symbol_atom("fp_line"),
      list({symbol_atom("start"), number_atom(line_ir.start.x), number_atom(gftp_y(line_ir.start.y))}),
      list({symbol_atom("end"), number_atom(line_ir.end.x), number_atom(gftp_y(line_ir.end.y))}),
      list({symbol_atom("layer"), string_atom(layer)}),
      list({symbol_atom("subclass"), number_atom(0.0), number_atom(197.0)}),
      list({symbol_atom("subclass_des"), string_atom("Board Geometry"), string_atom(subclass_layer)}),
      list({symbol_atom("width"), number_atom(line_ir.width)}),
  };
  append_tstamp(items, line_ir.source_stamp);
  return list(std::move(items));
}

std::string stack_export_name(const FootprintPadStackIR& stack) {
  if (!stack.name.empty()) return stack.name;
  if (!stack.id.empty()) return stack.id;
  return "padstack";
}

std::string gftp_pad_stack_name(const FootprintPadIR& pad, std::size_t index) {
  if (!pad.pad_stack.empty()) return pad.pad_stack;
  if (!pad.id.empty()) return "padstack-" + pad.id;
  if (!pad.number.empty()) return "padstack-" + pad.number;
  return "padstack-" + std::to_string(index);
}

auto find_referenced_stack(const std::vector<FootprintPadStackIR>& stacks, std::string_view name) {
  const auto exported_name = std::find_if(stacks.begin(), stacks.end(), [&](const auto& stack) {
    return stack_export_name(stack) == name;
  });
  if (exported_name != stacks.end()) return exported_name;
  return std::find_if(stacks.begin(), stacks.end(), [&](const auto& stack) { return stack.id == name; });
}

bool has_exported_stack_name(const std::vector<FootprintPadStackIR>& stacks, std::string_view name) {
  return std::any_of(stacks.begin(), stacks.end(), [&](const auto& stack) { return stack_export_name(stack) == name; });
}

FootprintPadStackIR stack_from_pad(const FootprintPadIR& pad, std::string name) {
  return {.id = std::move(name),
          .name = pad.pad_stack.empty() ? "" : pad.pad_stack,
          .type = pad.type,
          .size = pad.size,
          .shape = pad.shape,
          .drill_diameter = pad.drill_diameter,
          .drill_plated = pad.type != "np_thru_hole",
          .layers = pad.layers};
}

KicadPoint gftp_pad_stack_offset(const FootprintPadStackIR& stack) {
  const auto primary = std::find_if(stack.layer_shapes.begin(), stack.layer_shapes.end(), [](const auto& layer) {
    return layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu";
  });
  return primary == stack.layer_shapes.end() ? KicadPoint{} : primary->offset;
}

std::vector<FootprintPadStackIR> referenced_gftp_pad_stacks(const FootprintIR& footprint) {
  std::vector<FootprintPadStackIR> stacks;
  for (const auto& stack : footprint.pad_stacks) {
    const auto name = stack_export_name(stack);
    if (!name.empty() && !has_exported_stack_name(stacks, name)) stacks.push_back(stack);
  }
  for (std::size_t index = 0; index < footprint.pads.size(); ++index) {
    const auto& pad = footprint.pads[index];
    const auto name = gftp_pad_stack_name(pad, index);
    if (find_referenced_stack(stacks, name) == stacks.end()) stacks.push_back(stack_from_pad(pad, name));
  }
  return stacks;
}

SExprNode gftp_pad_stack_to_list(const FootprintPadStackIR& stack) {
  const auto raw_units = [](double millimetres) {
    return static_cast<double>(std::llround(millimetres * 1000000.0));
  };
  const auto shape_node = [](const FootprintPadStackLayerIR& layer) {
    const auto raw = [](double millimetres) {
      return static_cast<double>(std::llround(millimetres * 1000000.0));
    };
    if (layer.shape == "circle") {
      return list({symbol_atom("circle"), list({symbol_atom("diameter"), number_atom(raw(layer.size.x))}),
                   list({symbol_atom("offsetX"), number_atom(raw(layer.offset.x))}),
                   list({symbol_atom("offsetY"), number_atom(raw(-layer.offset.y))})});
    }
    const auto shape = layer.shape == "square" || layer.shape == "oval" ? layer.shape : "rectangle";
    return list({symbol_atom(shape), list({symbol_atom("width"), number_atom(raw(layer.size.x))}),
                 list({symbol_atom("height"), number_atom(raw(layer.size.y))}),
                 list({symbol_atom("offsetX"), number_atom(raw(layer.offset.x))}),
                 list({symbol_atom("offsetY"), number_atom(raw(-layer.offset.y))})});
  };
  auto layer_shapes = stack.layer_shapes;
  if (layer_shapes.empty()) {
    for (const auto& layer : stack.layers) {
      if (layer == "*.Mask") {
        layer_shapes.push_back({.layer = "F.Mask", .size = stack.size, .shape = stack.shape});
        layer_shapes.push_back({.layer = "B.Mask", .size = stack.size, .shape = stack.shape});
      } else {
        layer_shapes.push_back({.layer = layer, .size = stack.size, .shape = stack.shape});
      }
    }
  }
  const auto add_missing_layer = [&](std::string layer) {
    if (std::any_of(layer_shapes.begin(), layer_shapes.end(),
                    [&](const auto& item) { return item.layer == layer; })) return;
    const auto primary = std::find_if(layer_shapes.begin(), layer_shapes.end(), [](const auto& item) {
      return item.layer == "F.Cu" || item.layer == "B.Cu" || item.layer == "*.Cu";
    });
    auto inherited = primary == layer_shapes.end()
                         ? FootprintPadStackLayerIR{.size = stack.size, .shape = stack.shape}
                         : *primary;
    inherited.layer = std::move(layer);
    layer_shapes.push_back(std::move(inherited));
  };
  if (!stack.layer_shapes.empty()) {
    for (const auto& layer : stack.layers) {
      if (layer == "*.Mask") {
        add_missing_layer("F.Mask");
        add_missing_layer("B.Mask");
      } else {
        add_missing_layer(layer);
      }
    }
  }
  if (stack.drill_diameter) {
    add_missing_layer("F.Cu");
    add_missing_layer("*.Cu");
    add_missing_layer("B.Cu");
    std::stable_sort(layer_shapes.begin(), layer_shapes.end(), [](const auto& left, const auto& right) {
      const auto rank = [](std::string_view layer) {
        if (layer == "F.Cu") return 0;
        if (layer == "*.Cu") return 1;
        if (layer == "B.Cu") return 2;
        return 3;
      };
      return rank(left.layer) < rank(right.layer);
    });
  }
  std::vector<SExprNode> items{
      symbol_atom("gpadstack"),
      list({symbol_atom("version"), number_atom(20240311.0)}),
      list({symbol_atom("generator"), symbol_atom("Genesis")}),
      list({symbol_atom("type"), string_atom(stack.drill_diameter ? "through-pin" : "smd")}),
      list({symbol_atom("name"), string_atom(stack_export_name(stack))}),
      list({symbol_atom("units"), number_atom(5.0)}),
  };
  for (const auto& layer : layer_shapes) {
    if (layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu") {
      const bool top = layer.layer == "F.Cu";
      const bool bottom = layer.layer == "B.Cu";
      items.push_back(list({symbol_atom("design_layer"),
                            list({symbol_atom("name"), string_atom(top ? "BEGIN LAYER" : bottom ? "END LAYER" : "DEFAULT INTERNAL")}),
                            list({symbol_atom("layer"), number_atom(top ? 0.0 : bottom ? 2.0 : 1.0)}),
                            list({symbol_atom("mappedname"), string_atom(top ? "TOP" : bottom ? "BOTTOM" : "")}),
                            list({symbol_atom("mappedlayer"), number_atom(top ? 0.0 : bottom ? 127.0 : -1.0)}),
                            list({symbol_atom("regularpad"), shape_node(layer)})}));
      continue;
    }
    std::string type;
    if (layer.layer == "F.Mask") type = "mask_solder_top";
    else if (layer.layer == "B.Mask") type = "mask_solder_bottom";
    else if (layer.layer == "F.Paste") type = "mask_past_top";
    else if (layer.layer == "B.Paste") type = "mask_past_bottom";
    if (!type.empty()) items.push_back(list({symbol_atom("mask_layer"),
                                             list({symbol_atom("type"), string_atom(type)}),
                                             shape_node(layer)}));
  }
  if (stack.drill_diameter) {
    const auto size = number_atom(raw_units(*stack.drill_diameter));
    items.push_back(list({symbol_atom("drill"), list({symbol_atom("type"), number_atom(0.0)}),
                          list({symbol_atom("plating"), number_atom(0.0)}),
                          list({symbol_atom("size"), size, number_atom(raw_units(*stack.drill_diameter))}),
                          list({symbol_atom("positive"), number_atom(0.0)}),
                          list({symbol_atom("negative"), number_atom(0.0)})}));
  }
  return list(std::move(items));
}

SExprNode gftp_pad_to_list(const FootprintPadIR& pad, std::string pad_stack_name, KicadPoint stack_offset) {
  std::vector<SExprNode> items{
      symbol_atom("pad"),
      list({symbol_atom("padstack_name"), string_atom(std::move(pad_stack_name))}),
      string_atom(pad.number),
      list({symbol_atom("at"), number_atom(pad.at.x - stack_offset.x),
            number_atom(gftp_y(pad.at.y - stack_offset.y)), number_atom(pad.at.rotation)}),
  };
  append_tstamp(items, pad.source_stamp);
  return list(std::move(items));
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}

bool is_dfoo_lossless_source(const LosslessSemanticSource& source) {
  return source.format_id == "disa-json-dfoo" || source.format_id == "disa-xml-dfoo";
}

void append_gftp_lossless_properties(std::vector<SExprNode>& root,
                                     const std::optional<LosslessSemanticSource>& lossless_source) {
  if (!lossless_source || !is_dfoo_lossless_source(*lossless_source)) return;
  root.push_back(gftp_property_to_list(
      {.key = "KicadInteropLossless.SchemaVersion", .value = lossless_source->schema_version}));
  root.push_back(gftp_property_to_list({.key = "KicadInteropLossless.FormatId", .value = lossless_source->format_id}));
  root.push_back(gftp_property_to_list({.key = "KicadInteropLossless.Content", .value = lossless_source->content}));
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
    } else if (head == "gpadstack") {
      footprint.pad_stacks.push_back(parse_gpadstack(child));
    }
  }
  for (auto& pad : footprint.pads) {
    if (pad.pad_stack.empty()) continue;
    const auto stack = std::find_if(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& item) {
      return stack_export_name(item) == pad.pad_stack || item.id == pad.pad_stack;
    });
    if (stack == footprint.pad_stacks.end()) continue;
    pad.size = stack->size;
    pad.shape = stack->shape;
    pad.drill_diameter = stack->drill_diameter;
    pad.layers = stack->layers;
    const auto offset = gftp_pad_stack_offset(*stack);
    pad.at.x += offset.x;
    pad.at.y = gftp_y(pad.at.y) + offset.y;
    pad.type = stack->drill_diameter || stack->type == "through-pin"
                   ? (stack->drill_plated ? "thru_hole" : "np_thru_hole")
                   : "smd";
  }
  ast.ir.footprints.push_back(std::move(footprint));
  return ast;
}

std::string serialize_kicad_footprint_from_ir(const FootprintPackageIR& package, bool trailing_newline) {
  // 从 DFOO/IR 生成 KiCad 时必须显式写出 reference/value、线、焊盘、drill 和层列表。未知 KiCad
  // 原生节点不会从这里伪造，而是由 source-preserving 分支保留。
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

std::string serialize_gftp_footprint_from_ir(const FootprintPackageIR& package, bool trailing_newline,
                                             const std::optional<LosslessSemanticSource>& lossless_source) {
  const FootprintIR footprint = package.footprints.empty() ? FootprintIR{.name = "footprint"} : package.footprints.front();
  const std::string name = footprint.name.empty() ? "footprint" : footprint.name;

  FootprintTextIR reference_text;
  FootprintTextIR value_text;
  reference_text.kind = "reference";
  reference_text.value = footprint.reference.empty() ? "REF**" : footprint.reference;
  reference_text.layer = "F.SilkS";
  value_text.kind = "value";
  value_text.value = footprint.value.empty() ? name : footprint.value;
  value_text.layer = "F.SilkS";
  for (const auto& attribute : footprint.attributes) {
    if (is_reference_attribute(attribute.key)) reference_text = attribute.text;
    else if (is_value_attribute(attribute.key)) value_text = attribute.text;
  }
  if (!reference_text.source_stamp) reference_text.source_stamp = stable_uuid("reference|" + name + "|" + footprint.id);
  if (!value_text.source_stamp) value_text.source_stamp = stable_uuid("value|" + name + "|" + footprint.id);

  std::vector<SExprNode> root{symbol_atom("footprint"), string_atom(name)};
  root.push_back(list({symbol_atom("version"), number_atom(20260410.0)}));
  root.push_back(list({symbol_atom("generator"), symbol_atom("gpcbeditor")}));
  root.push_back(list({symbol_atom("layer"), string_atom("TOP")}));
  root.push_back(list({symbol_atom("descr"), string_atom(name)}));
  root.push_back(list({symbol_atom("tags"), string_atom(name)}));
  const auto pad_stacks = referenced_gftp_pad_stacks(footprint);
  for (const auto& stack : pad_stacks) root.push_back(gftp_pad_stack_to_list(stack));
  root.push_back(gftp_text_to_list("reference", reference_text.value, reference_text, 8, "Ref Des"));
  root.push_back(gftp_text_to_list("value", value_text.value.empty() ? name : value_text.value, value_text, 1,
                                   "Component Value"));
  for (const auto& attribute : footprint.attributes) {
    if (is_reference_attribute(attribute.key) || is_value_attribute(attribute.key)) continue;
    auto text = attribute.text;
    if (text.layer.empty()) text.layer = attribute.layer;
    if (!text.source_stamp) text.source_stamp = stable_uuid("user-text|" + name + "|" + attribute.id);
    const auto value = text.value.empty() ? attribute.value : text.value;
    root.push_back(gftp_text_to_list("user", value, text, 1, "User Text"));
  }
  for (const auto& property : footprint.properties) {
    if (!property.key.empty()) root.push_back(gftp_property_to_list(property));
  }
  for (const auto& attribute : footprint.attributes) {
    if (is_reference_attribute(attribute.key) || attribute.key.empty() ||
        has_property(footprint, attribute.key, attribute.value)) {
      continue;
    }
    root.push_back(gftp_property_to_list({.key = attribute.key, .value = attribute.value}));
  }
  append_gftp_lossless_properties(root, lossless_source);
  for (const auto& line : footprint.lines) root.push_back(gftp_line_to_list(line));
  for (std::size_t index = 0; index < footprint.pads.size(); ++index) {
    const auto requested_name = gftp_pad_stack_name(footprint.pads[index], index);
    const auto stack = find_referenced_stack(pad_stacks, requested_name);
    const auto exported_name = stack == pad_stacks.end() ? requested_name : stack_export_name(*stack);
    root.push_back(gftp_pad_to_list(footprint.pads[index], exported_name,
                                    stack == pad_stacks.end() ? KicadPoint{} : gftp_pad_stack_offset(*stack)));
  }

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
