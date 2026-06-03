#include "kicad_interop/footprint.hpp"

#include <algorithm>
#include <cmath>
#include <sstream>
#include <string>
#include <unordered_map>

namespace kicad_interop {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTolerance = 1e-6;

FootprintDiagnostic blocking(std::string code, std::string message, std::string path) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

template <typename Record>
std::unordered_map<std::string, const Record*> by_id(const std::vector<Record>& records) {
  std::unordered_map<std::string, const Record*> out;
  for (const auto& record : records) out[record.id] = &record;
  return out;
}

std::optional<std::vector<std::string>> kicad_layers_from_disa(const DisaPadStackRecord& stack,
                                                               std::vector<FootprintDiagnostic>& diagnostics,
                                                               std::string path) {
  std::vector<std::string> layers;
  for (const auto& layer : stack.layer_pad_shapes) {
    if (layer.layer == "TopLayer") layers.push_back("F.Cu");
    else if (layer.layer == "TopSolderMaskLayer") layers.push_back("F.Mask");
    else if (layer.layer == "TopPasteMaskLayer") layers.push_back("F.Paste");
    else if (layer.layer == "BottomLayer") layers.push_back("B.Cu");
    else if (layer.layer == "BottomSolderMaskLayer") layers.push_back("B.Mask");
    else if (layer.layer == "BottomPasteMaskLayer") layers.push_back("B.Paste");
    else diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO pad layer: " + layer.layer, path));
  }
  std::sort(layers.begin(), layers.end());
  layers.erase(std::unique(layers.begin(), layers.end()), layers.end());
  return layers.empty() ? std::nullopt : std::optional<std::vector<std::string>>(layers);
}

std::string map_graphic_layer(std::string_view layer, std::vector<FootprintDiagnostic>& diagnostics,
                              std::string path) {
  if (layer == "TopSilkscreenLayer") return "F.SilkS";
  if (layer == "TopAssemblyLayer") return "F.Fab";
  diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO footprint graphic layer: " +
                                                                std::string(layer),
                                 std::move(path)));
  return {};
}

std::string scalar(double value) {
  std::ostringstream out;
  out << format_s_expr_decimal(value);
  return out.str();
}

bool same(double left, double right) { return std::abs(left - right) <= kTolerance; }

void change(std::vector<FootprintSemanticChange>& changes, std::string path, std::string before,
            std::string after) {
  if (before != after) changes.push_back({std::move(path), std::move(before), std::move(after)});
}

void change_double(std::vector<FootprintSemanticChange>& changes, std::string path, double before, double after) {
  if (!same(before, after)) changes.push_back({std::move(path), scalar(before), scalar(after)});
}

}  // namespace

FootprintPackageIR footprint_package_from_disa_records(const DisaFootprintRecordSet& records,
                                                       std::vector<FootprintDiagnostic>& diagnostics) {
  // DFOO 的对象是引用图：Footprint 只保存 Pad 和 Shapes 引用，真正的几何散落在 PadStack、
  // PadShape、Rectangle、Polycurve2D 等记录里。这里先建立 ID 索引，再按 BUSPCI v1 子集把被引用对象
  // 投影到 KiCad footprint IR；任何“已被 Footprint 引用但暂不支持”的对象都产生 blocking 诊断，
  // 避免导出一个看似成功但缺焊盘、缺丝印或层语义错误的 `.kicad_mod`。
  const auto pads = by_id(records.pads);
  const auto stacks = by_id(records.pad_stacks);
  const auto pad_shapes = by_id(records.pad_shapes);
  const auto rectangles = by_id(records.rectangles);
  const auto segments = by_id(records.line_segments);
  const auto polycurves = by_id(records.polycurves);
  const auto texts = by_id(records.texts);
  const auto attributes = by_id(records.attributes);
  const auto lines = by_id(records.lines);

  FootprintPackageIR package;
  for (std::size_t footprint_index = 0; footprint_index < records.footprints.size(); ++footprint_index) {
    const auto& record = records.footprints[footprint_index];
    FootprintIR footprint;
    footprint.id = record.id;
    footprint.name = record.name.empty() ? record.id : record.name;
    footprint.value = footprint.name;
    footprint.reference = "REF**";

    for (const auto& pad_ref : record.pads) {
      const auto pad = pads.find(pad_ref);
      if (pad == pads.end()) {
        diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE", "DFOO footprint references a missing Pad: " + pad_ref,
                                       "$.Footprint[" + std::to_string(footprint_index) + "].Pad"));
        continue;
      }
      const auto stack = stacks.find(pad->second->pad_stack);
      if (stack == stacks.end()) {
        diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                       "DFOO Pad references a missing PadStack: " + pad->second->pad_stack,
                                       "$.Pad." + pad->second->id + ".PadStack"));
        continue;
      }
      std::string regular_pad;
      for (const auto& layer_shape : stack->second->layer_pad_shapes) {
        if (regular_pad.empty()) regular_pad = layer_shape.regular_pad;
        else if (regular_pad != layer_shape.regular_pad) {
          diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PADSTACK",
                                         "DFOO PadStack uses different RegularPad objects per layer.",
                                         "$.PadStack." + stack->second->id));
        }
      }
      const auto pad_shape = pad_shapes.find(regular_pad);
      if (pad_shape == pad_shapes.end() || pad_shape->second->shapes.size() != 1U) {
        diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                       "DFOO PadStack regular pad must reference one PadShape rectangle.",
                                       "$.PadStack." + stack->second->id));
        continue;
      }
      const auto rect = rectangles.find(pad_shape->second->shapes.front());
      if (rect == rectangles.end()) {
        diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE",
                                       "DFOO first pass only supports Rectangle pad shapes.",
                                       "$.PadShape." + pad_shape->second->id));
        continue;
      }
      auto layers = kicad_layers_from_disa(*stack->second, diagnostics, "$.PadStack." + stack->second->id);
      if (!layers) continue;
      footprint.pads.push_back({
          .id = pad->second->id,
          .number = pad->second->number,
          .at = {.x = pad->second->location.x + rect->second->position.x,
                 .y = pad->second->location.y + rect->second->position.y,
                 .rotation = (pad->second->rotation + rect->second->rotation) * 180.0 / kPi},
          .size = {.x = rect->second->width, .y = rect->second->height},
          .shape = "rect",
          .layers = *layers,
      });
    }

    for (const auto& shape_ref : record.shapes) {
      if (const auto line = lines.find(shape_ref); line != lines.end()) {
        const auto polycurve = polycurves.find(line->second->shape);
        if (polycurve == polycurves.end()) {
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                         "DFOO FootprintLine references a missing Polycurve2D: " + line->second->shape,
                                         "$.FootprintLine." + line->second->id + ".Shape"));
          continue;
        }
        const auto layer = map_graphic_layer(line->second->layer, diagnostics, "$.FootprintLine." + line->second->id);
        for (const auto& curve_ref : polycurve->second->curves) {
          const auto segment = segments.find(curve_ref);
          if (segment == segments.end()) {
            diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                           "DFOO Polycurve2D references a missing LineSegment2D: " + curve_ref,
                                           "$.Polycurve2D." + polycurve->second->id + ".Curve"));
            continue;
          }
          footprint.lines.push_back({.id = line->second->id,
                                     .start = segment->second->start,
                                     .end = segment->second->end,
                                     .layer = layer,
                                     .width = line->second->width});
        }
      } else if (const auto attr = attributes.find(shape_ref); attr != attributes.end()) {
        FootprintTextIR text{.id = attr->second->text, .kind = attr->second->key, .value = attr->second->value};
        if (const auto text_record = texts.find(attr->second->text); text_record != texts.end()) {
          text.value = text_record->second->text.empty() ? attr->second->value : text_record->second->text;
          text.at = text_record->second->at;
          text.font_size = text_record->second->font_size;
        }
        text.layer = map_graphic_layer(attr->second->layer, diagnostics, "$.FootprintAttribute." + attr->second->id);
        text.hidden = !attr->second->value_visible;
        footprint.attributes.push_back({.id = attr->second->id,
                                        .key = attr->second->key,
                                        .value = attr->second->value,
                                        .layer = text.layer,
                                        .text = text,
                                        .value_visible = attr->second->value_visible});
        if (attr->second->key == "Designator") footprint.reference = attr->second->value;
        else footprint.properties.push_back({.key = attr->second->key, .value = attr->second->value});
      } else {
        diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                       "DFOO footprint references an unsupported or missing shape object: " + shape_ref,
                                       "$.Footprint[" + std::to_string(footprint_index) + "].Shapes"));
      }
    }
    package.footprints.push_back(std::move(footprint));
  }
  return package;
}

bool has_blocking_footprint_diagnostic(const DisaFootprintPackage& package) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

LosslessSemanticSource make_footprint_lossless_source(std::string_view format_id, std::string_view source) {
  return {.schema_version = "1.0", .format_id = std::string(format_id), .content = std::string(source)};
}

std::optional<FootprintPackageIR> footprint_ir_from_lossless_source(const LosslessSemanticSource& source) {
  if (source.schema_version != "1.0" || source.format_id != "kicad-footprint") return std::nullopt;
  return parse_kicad_footprint(parse_s_expr_document(source.content)).ir;
}

std::vector<FootprintSemanticChange> diff_footprint_semantics(const FootprintPackageIR& before,
                                                              const FootprintPackageIR& after) {
  std::vector<FootprintSemanticChange> changes;
  change(changes, "footprints.count", std::to_string(before.footprints.size()), std::to_string(after.footprints.size()));
  const auto count = std::min(before.footprints.size(), after.footprints.size());
  for (std::size_t index = 0; index < count; ++index) {
    const auto& left = before.footprints[index];
    const auto& right = after.footprints[index];
    const std::string base = "footprints[" + std::to_string(index) + "]";
    change(changes, base + ".name", left.name, right.name);
    change(changes, base + ".pads.count", std::to_string(left.pads.size()), std::to_string(right.pads.size()));
    for (std::size_t pad = 0; pad < std::min(left.pads.size(), right.pads.size()); ++pad) {
      const auto& a = left.pads[pad];
      const auto& b = right.pads[pad];
      const std::string path = base + ".pads[" + std::to_string(pad) + "]";
      change(changes, path + ".number", a.number, b.number);
      change_double(changes, path + ".at.x", a.at.x, b.at.x);
      change_double(changes, path + ".at.y", a.at.y, b.at.y);
      change_double(changes, path + ".size.x", a.size.x, b.size.x);
      change_double(changes, path + ".size.y", a.size.y, b.size.y);
      change(changes, path + ".layers", std::to_string(a.layers.size()), std::to_string(b.layers.size()));
    }
    change(changes, base + ".lines.count", std::to_string(left.lines.size()), std::to_string(right.lines.size()));
    change(changes, base + ".attributes.count", std::to_string(left.attributes.size()),
           std::to_string(right.attributes.size()));
  }
  return changes;
}

}  // namespace kicad_interop
