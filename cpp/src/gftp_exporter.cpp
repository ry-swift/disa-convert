#include "disa_converter/sexpr.hpp"
#include "disa_converter/footprint.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <string_view>
#include <sstream>
namespace disa_converter {
namespace {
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
  if (layer == "Edge.Cuts") return "BoardOutlineLayer";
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
          .drill_size = pad.drill_size,
          .drill_plated = pad.type != "np_thru_hole",
          .layers = pad.layers};
}
Point2D gftp_pad_stack_offset(const FootprintPadStackIR& stack) {
  const auto primary = std::find_if(stack.layer_shapes.begin(), stack.layer_shapes.end(), [](const auto& layer) {
    return layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu";
  });
  return primary == stack.layer_shapes.end() ? Point2D{} : primary->offset;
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
  if (stack.drill_size) {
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
      list({symbol_atom("type"), string_atom(stack.drill_size ? "through-pin" : "smd")}),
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
  if (stack.drill_size) {
    items.push_back(list({symbol_atom("drill"), list({symbol_atom("type"), number_atom(0.0)}),
                          list({symbol_atom("plating"), number_atom(stack.drill_plated ? 0.0 : 1.0)}),
                          list({symbol_atom("size"), number_atom(raw_units(stack.drill_size->x)),
                                number_atom(raw_units(stack.drill_size->y))}),
                          list({symbol_atom("positive"), number_atom(0.0)}),
                          list({symbol_atom("negative"), number_atom(0.0)})}));
  }
  return list(std::move(items));
}
SExprNode gftp_pad_to_list(const FootprintPadIR& pad, std::string pad_stack_name, Point2D stack_offset) {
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
}  // namespace
std::string serialize_gftp(const FootprintPackageIR& package, bool trailing_newline) {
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
  for (const auto& line : footprint.lines) root.push_back(gftp_line_to_list(line));
  for (std::size_t index = 0; index < footprint.pads.size(); ++index) {
    const auto requested_name = gftp_pad_stack_name(footprint.pads[index], index);
    const auto stack = find_referenced_stack(pad_stacks, requested_name);
    const auto exported_name = stack == pad_stacks.end() ? requested_name : stack_export_name(*stack);
    root.push_back(gftp_pad_to_list(footprint.pads[index], exported_name,
                                    stack == pad_stacks.end() ? Point2D{} : gftp_pad_stack_offset(*stack)));
  }
  return print_s_expr_document({.expressions = {list(std::move(root))}},
                               {.trailing_newline = trailing_newline, .style = SExprPrintStyle::Expanded});
}

}  // namespace disa_converter
