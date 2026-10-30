#include "disa_converter/sexpr.hpp"
#include "disa_converter/footprint.hpp"
#include "gftp_exporter_helpers.hpp"
#include "gftp_pad_shape_exporter.hpp"
#include "gftp_semantic_bindings.hpp"
#include "disa_text_effects.hpp"
#include "footprint_geometry.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <optional>
#include <string_view>
#include <sstream>
#include <unordered_map>
namespace disa_converter {
namespace {
using detail::symbol_atom;
using detail::string_atom;
using detail::number_atom;
using detail::list;
using detail::source_stamp_atom;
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
SExprNode gftp_effects_to_list(const FootprintTextIR& text) {
  const double size = text.font_size > 0.0 ? text.font_size : 1.0;
  DisaFontDefinitionRecord fallback{};
  fallback.align = text.align;
  const auto projected = text.effects ? text.effects : detail::project_disa_text_effects(size, &fallback);
  const auto font = projected && projected->font ? *projected->font : TextEffects::Font{};
  const auto dimensions = font.size.value_or(Point2D{size, size});
  std::vector<SExprNode> fields{symbol_atom("font"),
      list({symbol_atom("size"), number_atom(dimensions.x), number_atom(dimensions.y)}),
      list({symbol_atom("thickness"), number_atom(font.thickness.value_or(0.15))})};
  if (font.bold) fields.push_back(list({symbol_atom("bold"), symbol_atom(*font.bold ? "yes" : "no")}));
  if (font.italic) fields.push_back(list({symbol_atom("italic"), symbol_atom(*font.italic ? "yes" : "no")}));
  if (font.face) fields.push_back(list({symbol_atom("face"), string_atom(*font.face)}));
  auto effects = list({symbol_atom("effects"), list(std::move(fields))});
  if (projected && !projected->justify.empty()) {
    std::vector<SExprNode> justify{symbol_atom("justify")};
    for (const auto& align : projected->justify) justify.push_back(symbol_atom(align));
    effects.items.push_back(list(std::move(justify)));
  }
  return effects;
}
double gftp_y(double value) { return -value; }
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
      list({symbol_atom("at"), number_atom(text.at.x), number_atom(gftp_y(text.at.y)),
            number_atom(std::round(text.at.rotation * 10000.0) / 10000.0)}),
      list({symbol_atom("layer"), string_atom(layer)}),
      list({symbol_atom("subclass"), number_atom(static_cast<double>(subclass)), number_atom(197.0)}),
      list({symbol_atom("subclass_des"), string_atom(std::move(subclass_name)), string_atom(layer)}),
  };
  // 原生 C0402/SOP8 gftp 的 fp_text 以直属 hide 原子控制可见性。
  if (text.hidden) items.push_back(symbol_atom("hide"));
  if (text.mirrored) items.push_back(list({symbol_atom("mirror"), number_atom(1)}));
  items.push_back(gftp_effects_to_list(text));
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
      symbol_atom(line_ir.dot_radius ? "fp_circle" : "fp_line"),
      list({symbol_atom(line_ir.dot_radius ? "center" : "start"), number_atom(line_ir.start.x), number_atom(gftp_y(line_ir.start.y))}),
      list({symbol_atom("end"), number_atom(line_ir.end.x), number_atom(gftp_y(line_ir.end.y))}),
      list({symbol_atom("layer"), string_atom(layer)}),
      list({symbol_atom("subclass"), number_atom(0.0), number_atom(197.0)}),
      list({symbol_atom("subclass_des"), string_atom("Board Geometry"), string_atom(subclass_layer)}),
      list({symbol_atom("width"), number_atom(line_ir.width)}),
  };
  if (line_ir.dot_radius) items.push_back(list({symbol_atom("fill"), symbol_atom("solid")}));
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
struct GftpPadStacks {
  std::vector<FootprintPadStackIR> values;
  std::unordered_map<std::string, std::size_t> names, ids;
  void append(FootprintPadStackIR stack) {
    names.emplace(stack_export_name(stack), values.size());
    ids.emplace(stack.id, values.size());
    values.push_back(std::move(stack));
  }
  const FootprintPadStackIR* find(const std::string& name) const {
    // 名称先于 ID；索引存拥有的键和下标，追加合成栈不会产生悬空引用。
    if (const auto match = names.find(name); match != names.end()) return &values[match->second];
    if (const auto match = ids.find(name); match != ids.end()) return &values[match->second];
    return nullptr;
  }
};
FootprintPadStackIR stack_from_pad(const FootprintPadIR& pad, std::string name) {
  FootprintPadStackIR result{};
  result.id = std::move(name);
  result.name = pad.pad_stack.empty() ? "" : pad.pad_stack;
  result.type = pad.type; result.size = pad.size; result.shape = pad.shape;
  result.drill_size = pad.drill_size; result.drill_plated = pad.type != "np_thru_hole";
  result.layers = pad.layers;
  result.drill_shape = pad.drill_shape; result.drill_rotation = pad.drill_rotation;
  return result;
}
GftpPadStacks referenced_gftp_pad_stacks(const FootprintIR& footprint) {
  GftpPadStacks stacks;
  for (const auto& stack : footprint.pad_stacks) {
    const auto name = stack_export_name(stack);
    if (!name.empty() && stacks.names.find(name) == stacks.names.end()) stacks.append(stack);
  }
  for (std::size_t index = 0; index < footprint.pads.size(); ++index) {
    const auto& pad = footprint.pads[index];
    const auto name = gftp_pad_stack_name(pad, index);
    if (!stacks.find(name)) stacks.append(stack_from_pad(pad, name));
  }
  return stacks;
}
SExprNode gftp_pad_stack_to_list(const FootprintPadStackIR& stack) {
  const auto frame = detail::common_pad_stack_frame(stack).value_or(detail::FootprintPadFrame{});
  const auto raw_units = [](double millimetres) {
    return static_cast<double>(std::llround(millimetres * 1000000.0));
  };
  auto layer_shapes = stack.layer_shapes;
  if (layer_shapes.empty()) {
    for (const auto& layer : stack.layers) {
      FootprintPadStackLayerIR projected{};
      projected.size = stack.size; projected.shape = stack.shape;
      if (layer == "*.Mask") {
        projected.layer = "F.Mask";
        layer_shapes.push_back(projected);
        projected.layer = "B.Mask";
      } else projected.layer = layer;
      layer_shapes.push_back(std::move(projected));
    }
  }
  const auto add_missing_layer = [&](std::string layer) {
    if (std::any_of(layer_shapes.begin(), layer_shapes.end(),
                    [&](const auto& item) { return item.layer == layer; })) return;
    const auto primary = std::find_if(layer_shapes.begin(), layer_shapes.end(), [](const auto& item) {
      return item.layer == "F.Cu" || item.layer == "B.Cu" || item.layer == "*.Cu";
    });
    auto inherited = primary == layer_shapes.end() ? FootprintPadStackLayerIR{} : *primary;
    if (primary == layer_shapes.end()) { inherited.size = stack.size; inherited.shape = stack.shape; }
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
      list({symbol_atom("type"), string_atom(!stack.drill_size ? "smd" :
          stack.drill_shape == FootprintDrillShape::Circle ? "through-pin" : "slot")}),
      list({symbol_atom("name"), string_atom(stack_export_name(stack))}),
      list({symbol_atom("units"), number_atom(5.0)}),
  };
  for (const auto& layer : layer_shapes) {
    if (layer.layer == "F.Cu" || layer.layer == "B.Cu" || layer.layer == "*.Cu") {
      const bool top = layer.layer == "F.Cu";
      const bool bottom = layer.layer == "B.Cu";
      std::vector<SExprNode> design{symbol_atom("design_layer"),
        list({symbol_atom("name"), string_atom(top ? "BEGIN LAYER" : bottom ? "END LAYER" : "DEFAULT INTERNAL")}),
        list({symbol_atom("layer"), number_atom(top ? 0.0 : bottom ? 2.0 : 1.0)}),
        list({symbol_atom("mappedname"), string_atom(top ? "TOP" : bottom ? "BOTTOM" : "")}),
        list({symbol_atom("mappedlayer"), number_atom(top ? 0.0 : bottom ? 127.0 : -1.0)}),
        list({symbol_atom("regularpad"), layer.regular_present ? detail::gftp_pad_shape_to_node(layer, frame, stack_export_name(stack) + ":" + layer.layer)
                                                              : list({symbol_atom("none")})})};
      // 真实 Genesis gpad 文件使用此拼写，不得改写成 thermalpad。
      if (layer.thermal_pad)
        design.push_back(list({symbol_atom("theramlpad"), detail::gftp_pad_shape_to_node(*layer.thermal_pad, frame)}));
      if (layer.anti_pad)
        design.push_back(list({symbol_atom("antipad"), detail::gftp_pad_shape_to_node(*layer.anti_pad, frame)}));
      items.push_back(list(std::move(design)));
      continue;
    }
    std::string type;
    if (layer.layer == "F.Mask") type = "mask_solder_top";
    else if (layer.layer == "B.Mask") type = "mask_solder_bottom";
    else if (layer.layer == "F.Paste") type = "mask_past_top";
    else if (layer.layer == "B.Paste") type = "mask_past_bottom";
    if (!type.empty()) items.push_back(list({symbol_atom("mask_layer"),
                                             list({symbol_atom("type"), string_atom(type)}),
                                             detail::gftp_pad_shape_to_node(layer, frame, stack_export_name(stack) + ":" + layer.layer)}));
  }
  if (stack.drill_size) {
    const bool swap = std::abs(std::sin(stack.drill_rotation - frame.rotation)) > 0.5;
    const auto size = swap ? Point2D{stack.drill_size->y, stack.drill_size->x} : *stack.drill_size;
    const double type = stack.drill_shape == FootprintDrillShape::Circle ? 0.0 :
                        stack.drill_shape == FootprintDrillShape::Oval ? 1.0 : 3.0;
    items.push_back(list({symbol_atom("drill"), list({symbol_atom("type"), number_atom(type)}),
                          list({symbol_atom("plating"), number_atom(stack.drill_plated ? 0.0 : 1.0)}),
                          list({symbol_atom("size"), number_atom(raw_units(size.x)),
                                number_atom(raw_units(size.y))}),
                          list({symbol_atom("positive"), number_atom(0.0)}),
                          list({symbol_atom("negative"), number_atom(0.0)})}));
  }
  return list(std::move(items));
}
SExprNode gftp_pad_to_list(const FootprintPadIR& pad, std::string pad_stack_name, detail::FootprintPadFrame frame) {
  constexpr double radians_to_degrees = 57.2957795130823208768;
  const double radians = pad.at.rotation / radians_to_degrees;
  // 共心层整体重基准；局部中心只随源 Pad 放置角旋转一次。
  const Point2D center{pad.at.x + std::cos(radians) * frame.center.x - std::sin(radians) * frame.center.y,
                       pad.at.y + std::sin(radians) * frame.center.x + std::cos(radians) * frame.center.y};
  std::vector<SExprNode> items{
      symbol_atom("pad"),
      list({symbol_atom("padstack_name"), string_atom(std::move(pad_stack_name))}),
      string_atom(pad.number),
      list({symbol_atom("at"), number_atom(center.x), number_atom(gftp_y(center.y)),
            number_atom(std::round((pad.at.rotation + frame.rotation * radians_to_degrees) * 10000.0) / 10000.0)}),
  };
  append_tstamp(items, pad.source_stamp);
  return list(std::move(items));
}
}  // namespace
std::string serialize_gftp(const FootprintPackageIR& package, bool trailing_newline) {
  FootprintIR fallback{};
  fallback.name = "footprint";
  const auto& footprint = package.footprints.empty() ? fallback : package.footprints.front();
  const std::string name = footprint.name.empty() ? "footprint" : footprint.name;
  FootprintTextIR reference_text;
  FootprintTextIR value_text;
  reference_text.kind = "reference";
  reference_text.value = footprint.reference.empty() ? "REF**" : footprint.reference;
  reference_text.layer = "F.SilkS";
  value_text.kind = "value";
  value_text.value = footprint.value.empty() ? name : footprint.value;
  value_text.layer = "F.SilkS";
  const FootprintAttributeIR* reference_source = nullptr;
  const FootprintAttributeIR* value_source = nullptr;
  for (const auto& attribute : footprint.attributes) {
    auto text = attribute.text;
    text.hidden = text.hidden || !attribute.value_visible;
    if (is_reference_attribute(attribute.key)) { reference_text = text; reference_source = &attribute; }
    else if (is_value_attribute(attribute.key)) { value_text = text; value_source = &attribute; }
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
  for (const auto& stack : pad_stacks.values) root.push_back(gftp_pad_stack_to_list(stack));
  root.push_back(gftp_text_to_list("reference", reference_text.value, reference_text, 8, "Ref Des"));
  root.push_back(gftp_text_to_list("value", value_text.value, value_text, 1,
                                   "Component Value"));
  for (const auto& attribute : footprint.attributes) {
    // 标准角色只有一个位置；其余同名属性仍作为可编辑user文字保留，不覆盖其值与样式。
    if (&attribute == reference_source || &attribute == value_source) continue;
    auto text = attribute.text;
    text.hidden = text.hidden || !attribute.value_visible;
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
    root.push_back(gftp_property_to_list({attribute.key, attribute.value}));
  }
  for (const auto& line : footprint.lines) root.push_back(gftp_line_to_list(line));
  std::vector<detail::SemanticBinding> region_bindings;
  for (const auto& region : footprint.keepouts)
    for (auto& node : detail::gftp_region_to_nodes(region)) {
      detail::gftp_bind(region_bindings, region.source_type, region.id, "$/" + std::to_string(root.size()));
      root.push_back(std::move(node));
    }
  for (std::size_t index = 0; index < footprint.pads.size(); ++index) {
    const auto requested_name = gftp_pad_stack_name(footprint.pads[index], index);
    const auto* stack = pad_stacks.find(requested_name);
    const auto exported_name = stack ? stack_export_name(*stack) : requested_name;
    const auto frame = stack ? detail::common_pad_stack_frame(*stack).value_or(detail::FootprintPadFrame{})
                              : detail::FootprintPadFrame{};
    detail::validate_native_pad_precision(footprint.pads[index], stack, frame);
    root.push_back(gftp_pad_to_list(footprint.pads[index], exported_name, frame));
  }
  auto document = list(std::move(root));
  const auto bindings = detail::collect_gftp_semantic_bindings(document, footprint, region_bindings);
  detail::append_semantic_properties(document, footprint.semantics, bindings);
  SExprPrintOptions options{};
  options.trailing_newline = trailing_newline;
  options.style = SExprPrintStyle::Expanded;
  return print_s_expr_document({{std::move(document)}, {}}, options);
}

}  // namespace disa_converter
