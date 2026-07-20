#include "kicad_interop/footprint.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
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
                                                               std::string path, bool through_hole) {
  std::vector<std::string> layers;
  bool has_copper = false;
  for (const auto& layer : stack.layer_pad_shapes) {
    if (layer.layer == "TopLayer") {
      layers.push_back("F.Cu");
      has_copper = true;
    } else if (layer.layer == "TopSolderMaskLayer") layers.push_back("F.Mask");
    else if (layer.layer == "TopPasteMaskLayer") layers.push_back("F.Paste");
    else if (layer.layer == "BottomLayer") {
      layers.push_back("B.Cu");
      has_copper = true;
    }
    else if (layer.layer == "BottomSolderMaskLayer") layers.push_back("B.Mask");
    else if (layer.layer == "BottomPasteMaskLayer") layers.push_back("B.Paste");
    else if (layer.layer == "InnerLayer") {
      layers.push_back("*.Cu");
      has_copper = true;
    }
    else diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO pad layer: " + layer.layer, path));
  }
  if (through_hole && has_copper) layers.push_back("*.Cu");
  std::sort(layers.begin(), layers.end());
  layers.erase(std::unique(layers.begin(), layers.end()), layers.end());
  if (std::find(layers.begin(), layers.end(), "*.Cu") != layers.end()) {
    layers.erase(std::remove(layers.begin(), layers.end(), "F.Cu"), layers.end());
    layers.erase(std::remove(layers.begin(), layers.end(), "B.Cu"), layers.end());
  }
  if (through_hole) {
    layers.erase(std::remove(layers.begin(), layers.end(), "F.Paste"), layers.end());
    layers.erase(std::remove(layers.begin(), layers.end(), "B.Paste"), layers.end());
  }
  return layers.empty() ? std::nullopt : std::optional<std::vector<std::string>>(layers);
}

std::string kicad_pad_layer_from_disa(std::string_view layer) {
  if (layer == "TopLayer") return "F.Cu";
  if (layer == "TopSolderMaskLayer") return "F.Mask";
  if (layer == "TopPasteMaskLayer") return "F.Paste";
  if (layer == "BottomLayer") return "B.Cu";
  if (layer == "BottomSolderMaskLayer") return "B.Mask";
  if (layer == "BottomPasteMaskLayer") return "B.Paste";
  if (layer == "InnerLayer") return "*.Cu";
  return {};
}

std::string map_graphic_layer(std::string_view layer, std::vector<FootprintDiagnostic>& diagnostics,
                              std::string path) {
  if (layer == "TopSilkscreenLayer") return "F.SilkS";
  if (layer == "TopAssemblyLayer") return "F.Fab";
  if (layer == "BottomSilkscreenLayer") return "B.SilkS";
  if (layer == "BottomAssemblyLayer") return "B.Fab";
  if (layer == "DocumentLayer") return "Dwgs.User";
  diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO footprint graphic layer: " +
                                                                std::string(layer),
                                 std::move(path)));
  return {};
}

struct PadShapeProjection {
  KicadPoint offset;
  KicadPoint size;
  double rotation = 0.0;
  std::string shape = "rect";
};

std::optional<PadShapeProjection> project_pad_shape(
    const DisaPadShapeRecord& shape,
    const std::unordered_map<std::string, const DisaRectangleRecord*>& rectangles,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    std::vector<FootprintDiagnostic>& diagnostics) {
  if (shape.shapes.size() != 1U) {
    diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                   "DFOO PadShape must reference exactly one supported geometry.",
                                   "$.PadShape." + shape.id));
    return std::nullopt;
  }
  const auto& shape_ref = shape.shapes.front();
  if (const auto rect = rectangles.find(shape_ref); rect != rectangles.end()) {
    return PadShapeProjection{.offset = rect->second->position,
                              .size = {.x = rect->second->width, .y = rect->second->height},
                              .rotation = rect->second->rotation,
                              .shape = "rect"};
  }
  if (const auto circle = circles.find(shape_ref); circle != circles.end()) {
    const double diameter = circle->second->radius * 2.0;
    return PadShapeProjection{.offset = circle->second->center,
                              .size = {.x = diameter, .y = diameter},
                              .rotation = 0.0,
                              .shape = "circle"};
  }
  diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE",
                                 "DFOO pad shape must reference Rectangle or Circle2D geometry.",
                                 "$.PadShape." + shape.id));
  return std::nullopt;
}

std::optional<double> drill_diameter_from_stack(
    const DisaPadStackRecord& stack,
    const std::unordered_map<std::string, const DisaCircleRecord*>& circles,
    std::vector<FootprintDiagnostic>& diagnostics) {
  if (!stack.drill) return std::nullopt;
  const auto circle = circles.find(stack.drill->hole_shape);
  if (circle == circles.end()) {
    diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE",
                                   "DFOO PadStack drill HoleShape must reference Circle2D geometry.",
                                   "$.PadStack." + stack.id + ".Drill.HoleShape"));
    return std::nullopt;
  }
  return circle->second->radius * 2.0;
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

std::string stamp_or_stable_uuid(const std::optional<std::string>& uuid, std::string_view footprint_name,
                                 std::string_view element_type, std::string_view id) {
  if (uuid && !uuid->empty()) return *uuid;
  return stable_uuid(std::string(element_type) + "|" + std::string(footprint_name) + "|" + std::string(id));
}

std::optional<std::string> derived_stamp(const std::optional<std::string>& source_stamp, std::string_view suffix) {
  if (!source_stamp || source_stamp->empty()) return std::nullopt;
  return stable_uuid(*source_stamp + "|" + std::string(suffix));
}

std::string pad_stack_display_name(const DisaPadStackRecord& stack) {
  if (!stack.name.empty()) return stack.name;
  if (!stack.id.empty()) return stack.id;
  return "padstack";
}

bool has_pad_stack(const FootprintIR& footprint, std::string_view name) {
  return std::any_of(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& stack) {
    return stack.name == name;
  });
}

void append_pad_stack_if_missing(FootprintIR& footprint, const DisaPadStackRecord& stack,
                                 const PadShapeProjection& projected_shape,
                                 const std::optional<double>& drill_diameter,
                                 const std::vector<std::string>& layers,
                                 std::vector<FootprintPadStackLayerIR> layer_shapes) {
  const auto name = pad_stack_display_name(stack);
  if (has_pad_stack(footprint, name)) return;
  footprint.pad_stacks.push_back({.id = stack.id,
                                  .name = name,
                                  .type = stack.pad_stack_type,
                                  .size = projected_shape.size,
                                  .shape = projected_shape.shape,
                                  .drill_diameter = drill_diameter,
                                  .drill_plated = !stack.drill || stack.drill->plated,
                                  .layers = layers,
                                  .layer_shapes = std::move(layer_shapes)});
}

KicadPoint arc_point(const DisaArcRecord& arc, double angle) {
  return {.x = arc.center.x + std::cos(angle) * arc.radius,
          .y = arc.center.y + std::sin(angle) * arc.radius};
}

void append_arc_segments(FootprintIR& footprint, const DisaArcRecord& arc, std::string owner_id,
                         std::optional<std::string> owner_stamp, std::string layer, double width) {
  double delta = arc.end_angle - arc.start_angle;
  if (std::abs(delta) <= kTolerance) delta = 2.0 * kPi;
  const auto steps = std::clamp(static_cast<int>(std::ceil(std::abs(delta) / (kPi / 18.0))), 4, 64);
  KicadPoint previous = arc_point(arc, arc.start_angle);
  for (int index = 1; index <= steps; ++index) {
    const double t = static_cast<double>(index) / static_cast<double>(steps);
    const KicadPoint next = arc_point(arc, arc.start_angle + delta * t);
    const std::string suffix = "arc" + std::to_string(index);
    footprint.lines.push_back({.id = owner_id + "-arc" + std::to_string(index),
                               .source_stamp = derived_stamp(owner_stamp, suffix),
                               .start = previous,
                               .end = next,
                               .layer = layer,
                               .width = width});
    previous = next;
  }
}

void append_circle_segments(FootprintIR& footprint, const DisaCircleRecord& circle, std::string owner_id,
                            std::optional<std::string> owner_stamp, std::string layer, double width) {
  append_arc_segments(footprint,
                      {.id = circle.id,
                       .center = circle.center,
                       .radius = circle.radius,
                       .start_angle = 0.0,
                       .end_angle = 2.0 * kPi},
                      std::move(owner_id), std::move(owner_stamp), std::move(layer), width);
}

void append_polycurve_lines(FootprintIR& footprint, const DisaPolycurveRecord& polycurve,
                            const std::unordered_map<std::string, const DisaLineSegmentRecord*>& segments,
                            const std::unordered_map<std::string, const DisaArcRecord*>& arcs,
                            std::string owner_id, std::optional<std::string> owner_stamp, std::string layer, double width,
                            std::vector<FootprintDiagnostic>& diagnostics) {
  for (std::size_t index = 0; index < polycurve.curves.size(); ++index) {
    const auto& curve_ref = polycurve.curves[index];
    const auto segment_stamp =
        polycurve.curves.size() == 1U ? owner_stamp : derived_stamp(owner_stamp, std::to_string(index));
    if (const auto segment = segments.find(curve_ref); segment != segments.end()) {
      footprint.lines.push_back({.id = owner_id + "-" + std::to_string(index),
                                 .source_stamp = segment_stamp,
                                 .start = segment->second->start,
                                 .end = segment->second->end,
                                 .layer = layer,
                                 .width = width});
      continue;
    }
    if (const auto arc = arcs.find(curve_ref); arc != arcs.end()) {
      append_arc_segments(footprint, *arc->second, owner_id + "-" + std::to_string(index), segment_stamp, layer, width);
      continue;
    }
    diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                   "DFOO Polycurve2D references a missing LineSegment2D or Arc2D: " + curve_ref,
                                   "$.Polycurve2D." + polycurve.id + ".Curve"));
  }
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
  // PadShape、Rectangle、Circle2D、Polycurve2D 等记录里。这里先建立 ID 索引，再把可表达对象
  // 投影到 KiCad footprint IR；任何“已被 Footprint 引用但暂不支持”的对象都产生 blocking 诊断，
  // 避免导出一个看似成功但缺焊盘、缺丝印或层语义错误的 `.kicad_mod`。
  const auto pads = by_id(records.pads);
  const auto stacks = by_id(records.pad_stacks);
  const auto pad_shapes = by_id(records.pad_shapes);
  const auto rectangles = by_id(records.rectangles);
  const auto circles = by_id(records.circles);
  const auto arcs = by_id(records.arcs);
  const auto segments = by_id(records.line_segments);
  const auto polycurves = by_id(records.polycurves);
  const auto polygons = by_id(records.polygons);
  const auto regions = by_id(records.regions);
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
      std::vector<FootprintPadStackLayerIR> layer_shapes;
      std::optional<PadShapeProjection> projected_shape;
      bool projected_from_copper = false;
      for (const auto& layer_shape : stack->second->layer_pad_shapes) {
        const auto pad_shape = pad_shapes.find(layer_shape.regular_pad);
        if (pad_shape == pad_shapes.end()) {
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                         "DFOO PadStack regular pad must reference one PadShape geometry.",
                                         "$.PadStack." + stack->second->id));
          continue;
        }
        const auto layer_projection = project_pad_shape(*pad_shape->second, rectangles, circles, diagnostics);
        if (!layer_projection) continue;
        const auto layer = kicad_pad_layer_from_disa(layer_shape.layer);
        if (layer.empty()) continue;
        layer_shapes.push_back({.layer = layer,
                                .size = layer_projection->size,
                                .offset = layer_projection->offset,
                                .shape = layer_projection->shape});
        const bool copper = layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu";
        if (!projected_shape || (copper && !projected_from_copper)) {
          projected_shape = *layer_projection;
          projected_from_copper = copper;
        }
      }
      if (!projected_shape) continue;
      const auto drill_diameter = drill_diameter_from_stack(*stack->second, circles, diagnostics);
      if (stack->second->drill && !drill_diameter) continue;
      const bool through_hole = drill_diameter.has_value();
      auto layers = kicad_layers_from_disa(*stack->second, diagnostics,
                                           "$.PadStack." + stack->second->id, through_hole);
      if (!layers) continue;
      append_pad_stack_if_missing(footprint, *stack->second, *projected_shape, drill_diameter, *layers,
                                  std::move(layer_shapes));
      std::string pad_type = "smd";
      if (through_hole) pad_type = stack->second->drill->plated ? "thru_hole" : "np_thru_hole";
      footprint.pads.push_back({
          .id = pad->second->id,
          .source_stamp = stamp_or_stable_uuid(pad->second->uuid, footprint.name, "pad", pad->second->id),
          .number = pad->second->number,
          .pad_stack = pad_stack_display_name(*stack->second),
          .type = pad_type,
          .at = {.x = pad->second->location.x + projected_shape->offset.x,
                 .y = pad->second->location.y + projected_shape->offset.y,
                 .rotation = (pad->second->rotation + projected_shape->rotation) * 180.0 / kPi},
          .size = projected_shape->size,
          .shape = projected_shape->shape,
          .drill_diameter = drill_diameter,
          .layers = *layers,
      });
    }

    for (const auto& shape_ref : record.shapes) {
      if (const auto line = lines.find(shape_ref); line != lines.end()) {
        const auto polycurve = polycurves.find(line->second->shape);
        const auto layer = map_graphic_layer(line->second->layer, diagnostics, "$.FootprintLine." + line->second->id);
        if (layer.empty()) continue;
        const auto line_stamp = stamp_or_stable_uuid(line->second->uuid, footprint.name, "line", line->second->id);
        if (polycurve != polycurves.end()) {
          append_polycurve_lines(footprint, *polycurve->second, segments, arcs, line->second->id, line_stamp, layer,
                                 line->second->width, diagnostics);
          continue;
        }
        if (const auto circle = circles.find(line->second->shape); circle != circles.end()) {
          append_circle_segments(footprint, *circle->second, line->second->id, line_stamp, layer, line->second->width);
          continue;
        }
        if (const auto arc = arcs.find(line->second->shape); arc != arcs.end()) {
          append_arc_segments(footprint, *arc->second, line->second->id, line_stamp, layer, line->second->width);
          continue;
        }
        {
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                         "DFOO FootprintLine references a missing Polycurve2D/Circle2D/Arc2D: " +
                                             line->second->shape,
                                         "$.FootprintLine." + line->second->id + ".Shape"));
          continue;
        }
      } else if (const auto region = regions.find(shape_ref); region != regions.end()) {
        const auto polygon = polygons.find(region->second->shape);
        if (polygon == polygons.end()) {
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                         "DFOO FootprintRegion references a missing Polygon2D: " +
                                             region->second->shape,
                                         "$.FootprintRegion." + region->second->id + ".Shape"));
          continue;
        }
        const auto layer = map_graphic_layer(region->second->layer, diagnostics,
                                             "$.FootprintRegion." + region->second->id);
        if (layer.empty()) continue;
        const auto region_stamp = stamp_or_stable_uuid(region->second->uuid, footprint.name, "region", region->second->id);
        const auto outline = polycurves.find(polygon->second->outline);
        if (outline == polycurves.end()) {
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                         "DFOO Polygon2D references a missing outline Polycurve2D: " +
                                             polygon->second->outline,
                                         "$.Polygon2D." + polygon->second->id + ".Outline"));
          continue;
        }
        constexpr double kRegionOutlineWidth = 0.01;
        append_polycurve_lines(footprint, *outline->second, segments, arcs, region->second->id, region_stamp, layer,
                               kRegionOutlineWidth, diagnostics);
        for (const auto& hole_ref : polygon->second->holes) {
          const auto hole = polycurves.find(hole_ref);
          if (hole == polycurves.end()) {
            diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                           "DFOO Polygon2D references a missing hole Polycurve2D: " + hole_ref,
                                           "$.Polygon2D." + polygon->second->id + ".Hole"));
            continue;
          }
          append_polycurve_lines(footprint, *hole->second, segments, arcs, region->second->id + "-hole",
                                 derived_stamp(region_stamp, "hole"), layer, kRegionOutlineWidth, diagnostics);
        }
      } else if (const auto attr = attributes.find(shape_ref); attr != attributes.end()) {
        FootprintTextIR text{.id = attr->second->text,
                             .source_stamp = stamp_or_stable_uuid(attr->second->uuid, footprint.name, "text",
                                                                   attr->second->id),
                             .kind = attr->second->key,
                             .value = attr->second->value};
        if (const auto text_record = texts.find(attr->second->text); text_record != texts.end()) {
          if (text_record->second->uuid) text.source_stamp = text_record->second->uuid;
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
      change(changes, path + ".type", a.type, b.type);
      change(changes, path + ".shape", a.shape, b.shape);
      change_double(changes, path + ".at.x", a.at.x, b.at.x);
      change_double(changes, path + ".at.y", a.at.y, b.at.y);
      change_double(changes, path + ".size.x", a.size.x, b.size.x);
      change_double(changes, path + ".size.y", a.size.y, b.size.y);
      change(changes, path + ".drillDiameter", a.drill_diameter ? scalar(*a.drill_diameter) : "",
             b.drill_diameter ? scalar(*b.drill_diameter) : "");
      change(changes, path + ".layers", std::to_string(a.layers.size()), std::to_string(b.layers.size()));
    }
    change(changes, base + ".lines.count", std::to_string(left.lines.size()), std::to_string(right.lines.size()));
    change(changes, base + ".attributes.count", std::to_string(left.attributes.size()),
           std::to_string(right.attributes.size()));
  }
  return changes;
}

}  // namespace kicad_interop
