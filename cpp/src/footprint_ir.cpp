#include "disa_converter/footprint.hpp"
#include "footprint_geometry.hpp"
#include "footprint_pad_layers.hpp"
#include "footprint_pad_outline.hpp"
#include "footprint_thermal_geometry.hpp"
#include "footprint_region_geometry.hpp"
#include "footprint_image_geometry.hpp"
#include "disa_geometry.hpp"
#include "footprint_attribute_projection.hpp"
#include "disa_footprint_props.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <unordered_set>
namespace disa_converter {
namespace {
constexpr double kPi = 3.14159265358979323846;
using detail::append_footprint_curve_lines;
using detail::project_drill_shape;
using detail::project_pad_shape;
using detail::stamp_or_stable_uuid;
FootprintDiagnostic blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}

template <typename Record>
std::unordered_map<std::string, const Record*> by_id(const std::vector<Record>& records) {
  std::unordered_map<std::string, const Record*> out;
  for (const auto& record : records) out[record.id] = &record;
  return out;
}

std::optional<std::vector<std::string>> gftp_layers_from_disa(
    const std::vector<FootprintPadStackLayerIR>& shapes, std::vector<FootprintDiagnostic>& diagnostics,
    std::string path) {
  std::vector<std::string> layers;
  bool has_copper = false;
  for (const auto& shape : shapes) {
    layers.push_back(shape.layer);
    if (shape.regular_present && (shape.layer == "F.Cu" || shape.layer == "B.Cu" || shape.layer == "*.Cu"))
      has_copper = true;
  }
  if (!has_copper)
    diagnostics.push_back(blocking("UNSUPPORTED_DFOO_PAD_SHAPE", "DFOO PadStack has no positive copper shape.", path));
  std::sort(layers.begin(), layers.end());
  layers.erase(std::unique(layers.begin(), layers.end()), layers.end());
  return !has_copper || layers.empty() ? std::nullopt : std::optional<std::vector<std::string>>(layers);
}

std::string physical_layer_from_disa(std::string_view layer) {
  if (layer == "TopLayer") return "F.Cu";
  if (layer == "TopSolderMaskLayer") return "F.Mask";
  if (layer == "TopPasteMaskLayer") return "F.Paste";
  if (layer == "BottomLayer") return "B.Cu";
  if (layer == "BottomSolderMaskLayer") return "B.Mask";
  if (layer == "BottomPasteMaskLayer") return "B.Paste";
  if (layer == "InnerLayer") return "*.Cu";
  if (layer == "BoardOutlineLayer") return "Edge.Cuts";
  return {};
}

std::string map_graphic_layer(std::string_view layer, std::vector<FootprintDiagnostic>& diagnostics,
                              std::string path) {
  if (const auto physical_layer = physical_layer_from_disa(layer); !physical_layer.empty()) return physical_layer;
  if (layer == "TopSilkscreenLayer") return "F.SilkS";
  if (layer == "TopAssemblyLayer") return "F.Fab";
  if (layer == "BottomSilkscreenLayer") return "B.SilkS";
  if (layer == "BottomAssemblyLayer") return "B.Fab";
  if (layer == "DocumentLayer") return "Dwgs.User";
  // DISA 图形层允许自定义名称；完整保留名称，避免猜测机械层或复合层的用途。
  if (layer.find_first_not_of(" \t\r\n") != std::string_view::npos) return std::string(layer);
  diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO footprint graphic layer: " +
                                                                std::string(layer),
                                 std::move(path)));
  return {};
}

std::string pad_stack_display_name(const DisaPadStackRecord& stack) {
  if (!stack.name.empty()) return stack.name;
  if (!stack.id.empty()) return stack.id;
  return "padstack";
}

void append_pad_stack(FootprintIR& footprint, const DisaPadStackRecord& stack, const std::string& name,
                                  const FootprintPadShapeIR& projected_shape,
                                 const std::optional<Point2D>& drill_size,
                                 const std::vector<std::string>& layers,
                                 std::vector<FootprintPadStackLayerIR> layer_shapes, Point2D drill_offset,
                                 FootprintDrillShape drill_shape, double drill_rotation) {
  // 原生类型按实际孔几何选择，源声明类别由语义 property 单独保留。
  footprint.pad_stacks.push_back({stack.id, name,
      !drill_size ? "smd" : drill_shape == FootprintDrillShape::Circle ? "through-pin" : "slot",
      projected_shape.size, projected_shape.shape, drill_size, !stack.drill || stack.drill->plated,
      layers, std::move(layer_shapes), drill_offset, drill_shape, drill_rotation});
}
}  // namespace

FootprintPackageIR footprint_package_from_disa_records(const DisaFootprintRecordSet& records,
                                                       std::vector<FootprintDiagnostic>& diagnostics,
                                                       std::size_t max_curve_segments) {
  std::size_t projected_identity_bytes = 0;
  // DFOO 的对象是引用图：Footprint 只保存 Pad 和 Shapes 引用，真正的几何散落在 PadStack、
  // PadShape、Rectangle、Circle2D、Polycurve2D 等记录里。这里先建立 ID 索引，再把可表达对象
  // 投影到 GFTP 所需的 footprint IR；任何已被引用但暂不支持的对象都产生 blocking 诊断，
  // 避免导出缺焊盘、缺丝印或层语义错误的文件。
  const auto pads = by_id(records.pads);
  const auto stacks = by_id(records.pad_stacks);
  const auto pad_shapes = by_id(records.pad_shapes);
  const auto rectangles = by_id(records.rectangles);
  const auto circles = by_id(records.circles);
  const auto strokes = by_id(records.strokes);
  detail::DisaSymbolMaps curve_maps;
  curve_maps.max_curve_segments = max_curve_segments;
  curve_maps.rectangles = rectangles;
  curve_maps.circles = circles;
  curve_maps.arcs = by_id(records.arcs);
  curve_maps.line_segments = by_id(records.line_segments);
  curve_maps.polycurves = by_id(records.polycurves);
  curve_maps.ellipses = by_id(records.ellipses);
  curve_maps.beziers = by_id(records.beziers);
  curve_maps.elliptic_arcs = by_id(records.elliptic_arcs);
  curve_maps.ngons = by_id(records.ngons);
  const auto regions = by_id(records.regions);
  const auto images = by_id(records.images);
  const auto texts = by_id(records.texts);
  const auto attributes = by_id(records.attributes);
  const auto lines = by_id(records.lines);
  const auto fonts = by_id(records.fonts);
  const auto polygons = by_id(records.polygons);

  FootprintPackageIR package;
  std::unordered_set<std::string_view> warned_keepouts;
  std::unordered_map<std::string, bool> normalized_stacks;
  for (std::size_t footprint_index = 0; footprint_index < records.footprints.size(); ++footprint_index) {
    const auto& record = records.footprints[footprint_index];
    FootprintIR footprint;
    footprint.id = record.id;
    footprint.name = record.name.empty() ? record.id : record.name;
    footprint.value = footprint.name;
    footprint.reference = "REF**";
    if (record.package_height_max)
      footprint.properties.push_back({std::string(detail::kFootprintHeightProperty), *record.package_height_max});
    if (const auto semantics = records.semantic_properties.find(record.id); semantics != records.semantic_properties.end())
      footprint.semantics = semantics->second;
    std::unordered_map<std::string, std::size_t> stack_names;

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
      std::optional<FootprintPadShapeIR> projected_shape;
      bool projected_from_copper = false;
      if (((stack->second->pad_stack_type == "SMDPad" || stack->second->pad_stack_type == "smd") && stack->second->drill) ||
          ((stack->second->pad_stack_type == "ThroughPad" || stack->second->pad_stack_type == "through-pin") && !stack->second->drill)) {
        diagnostics.push_back(blocking("INVALID_DISA_PADSTACK", "焊盘类型与钻孔声明不一致",
                                       "$.PadStack." + stack->second->id));
        continue;
      }
      const auto merged_layers = detail::merge_disa_pad_layer_roles(*stack->second, diagnostics);
      if (!merged_layers) continue;
      const auto legacy = detail::legacy_pad_normalization(*stack->second, pad_shapes, rectangles, circles);
      for (const auto& layer_shape : *merged_layers) {
        const auto projection = [&](const std::string& reference, bool approximate = false,
                                    bool thermal = false) -> std::optional<FootprintPadShapeIR> {
          if (reference.empty()) return std::nullopt;
          const auto shape = pad_shapes.find(reference);
          if (shape != pad_shapes.end()) {
            const bool polygon_only = !shape->second->shapes.empty() && std::all_of(
                shape->second->shapes.begin(), shape->second->shapes.end(), [&](const auto& id) {
                  return polygons.find(id) != polygons.end();
                });
            if (thermal && polygon_only)
              return detail::project_thermal_pad_shape(*shape->second, records, curve_maps, diagnostics);
            return project_pad_shape(*shape->second, rectangles, circles, strokes, curve_maps, records,
                diagnostics, approximate, approximate ? legacy.rounded_radius : std::nullopt);
          }
          diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE", "焊盘形状引用不存在: " + reference,
                                         "$.PadStack." + stack->second->id));
          return std::nullopt;
        };
        auto regular = projection(layer_shape.regular_pad, true);
        if (regular && legacy.rectangle) {
          if (legacy.common_shift) {
            regular->offset.x -= legacy.common_shift->x;
            regular->offset.y -= legacy.common_shift->y;
          } else regular->offset = {};
          if (legacy.restore_circle) {
            regular->shape = "circle";
            regular->size.y = regular->size.x;
          }
        }
        const auto thermal = projection(layer_shape.thermal_pad, false, true);
        const auto anti = projection(layer_shape.anti_pad);
        if (anti && anti->shape == "custom") {
          diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "多边形隔离负片尚未支持",
                                         "$.PadStack." + stack->second->id + ".LayerPadShape"));
          continue;
        }
        const auto layer = layer_shape.layer == "MultipleLayer" ? "*.Cu" : physical_layer_from_disa(layer_shape.layer);
        if (layer.empty() || layer == "Edge.Cuts") {
          diagnostics.push_back(blocking("UNSUPPORTED_DFOO_LAYER", "Unsupported DFOO pad layer: " +
                                                                       layer_shape.layer,
                                         "$.PadStack." + stack->second->id));
          continue;
        }
        const bool copper = layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu";
        if (!copper && (thermal || anti)) {
          diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "非铜层的热焊盘与隔离形状映射待验证",
                                         "$.PadStack." + stack->second->id + ".LayerPadShape"));
          continue;
        }
        if (regular && (regular->size.x <= 0.0 || regular->size.y <= 0.0)) {
          if ((layer == "F.Paste" || layer == "B.Paste") &&
              regular->size.x >= 0 && regular->size.y >= 0) continue;
          else diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "零面积常规焊盘尚无目标制造表达",
                                                "$.PadShape." + layer_shape.regular_pad));
          continue;
        }
        if (!regular && !thermal && !anti) continue;
        const auto shape = regular.value_or(FootprintPadShapeIR{});
        const FootprintPadStackLayerIR projected{layer, shape.size, shape.offset,
          shape.shape, regular.has_value(), thermal, anti, shape.source_id,
          shape.rotation, shape.chamfer_radius, shape.outline, shape.approximation_error_mm};
        layer_shapes.push_back(projected);
        if (layer_shape.layer == "MultipleLayer") {
          for (const auto* outside : {"F.Cu", "B.Cu"}) {
            auto copy = projected;
            copy.layer = outside;
            layer_shapes.push_back(std::move(copy));
          }
        }
        if (regular && (!projected_shape || (copper && !projected_from_copper))) {
          projected_shape = *regular;
          projected_from_copper = copper;
        }
      }
      if (!projected_shape) {
        diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "仅含负片形状或机械孔的焊盘栈映射待验证",
                                       "$.PadStack." + stack->second->id));
        continue;
      }
      std::unordered_map<std::string, bool> seen_layers;
      for (const auto& shape : layer_shapes)
        if (!seen_layers.emplace(shape.layer, true).second)
          diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "同层焊盘重复定义，合并规则待验证",
                                         "$.PadStack." + stack->second->id + ".LayerPadShape"));
      const auto drill = project_drill_shape(*stack->second, rectangles, circles, curve_maps, diagnostics);
      if (stack->second->drill && !drill) continue;
      const auto drill_size = drill ? std::optional<Point2D>{drill->size} : std::nullopt;
      const auto drill_shape = !drill || drill->shape == "circle" ? FootprintDrillShape::Circle :
          drill->shape == "oval" ? FootprintDrillShape::Oval : FootprintDrillShape::Rectangle;
      const bool through_hole = drill.has_value();
      auto layers = gftp_layers_from_disa(layer_shapes, diagnostics,
                                           "$.PadStack." + stack->second->id);
      if (!layers) continue;
      const auto stack_name = pad_stack_display_name(*stack->second);
      const auto [existing, inserted] = stack_names.emplace(stack_name, footprint.pad_stacks.size());
      if (!inserted && footprint.pad_stacks[existing->second].id != stack->second->id) {
        diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "不同焊盘栈重名，无法唯一绑定 padstack_name",
                                       "$.PadStack." + stack->second->id + ".Name"));
        continue;
      }
      if (inserted) append_pad_stack(footprint, *stack->second, stack_name, *projected_shape, drill_size, *layers,
                                    std::move(layer_shapes), drill ? drill->offset : Point2D{},
                                    drill_shape, drill ? drill->rotation : 0);
      if (inserted) {
        try { detail::normalize_regular_pad_axes(footprint.pad_stacks.back(), records, curve_maps); }
        catch (const detail::GeometryResourceLimit& error) {
          diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what(), "$.PadStack." + stack->second->id));
        } catch (const detail::GeometryPrecisionLimit& error) {
          diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what(), "$.PadStack." + stack->second->id));
        } catch (const std::exception& error) {
          diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", error.what(), "$.PadStack." + stack->second->id));
        }
      }
      if (inserted && legacy.rectangle && normalized_stacks.emplace(stack->second->id, true).second) {
        diagnostics.push_back({"warning", "FOOTPRINT_LEGACY_PAD_ORIGIN_NORMALIZED",
            "焊盘栈 " + stack->second->id + " 的矩形 " + legacy.rectangle->id +
                (legacy.common_shift
                    ? " 使用历史三层独立阻焊定位写法，按铜中心共同重基准，保留层间差、实例位置与旋转"
                    : " 使用历史半宽/半高定位写法，局部中心恢复原点并保留实例位置与旋转"),
            "$.PadStack." + stack->second->id});
        if (legacy.restore_circle)
          diagnostics.push_back({"warning", "FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED",
              "焊盘栈 " + stack->second->id + " 的矩形 " + legacy.rectangle->id +
                  " 缺少历史圆角类型声明，按完整通孔栈与半边长倒角特征恢复圆形；原始语义保留",
              "$.PadStack." + stack->second->id});
        if (legacy.rounded_radius) {
          const auto identity = "焊盘栈 " + stack->second->id + " 的矩形 " + legacy.rectangle->id;
          diagnostics.push_back({"warning", "FOOTPRINT_LEGACY_PAD_SHAPE_NORMALIZED",
              identity + " 按历史三层百分比恢复圆角半径" + std::to_string(*legacy.rounded_radius) +
                  "mm，原始语义保留", "$.PadStack." + stack->second->id});
          diagnostics.push_back({"warning", "FOOTPRINT_PAD_APPROXIMATED",
              identity + " 以自定义焊盘保留圆角轮廓，采样误差不超过0.0009mm；" +
                  "与放置量化合计不得超过0.001mm", "$.PadStack." + stack->second->id});
        }
      }
      std::string pad_type = "smd";
      if (through_hole) pad_type = stack->second->drill->plated ? "thru_hole" : "np_thru_hole";
      footprint.pads.push_back({
          pad->second->id,
          stamp_or_stable_uuid(pad->second->uuid, footprint.name, "pad", pad->second->id),
          pad->second->number, stack_name, pad_type,
          {pad->second->location.x, pad->second->location.y, pad->second->rotation * 180.0 / kPi},
          projected_shape->size, projected_shape->shape, drill_size, *layers,
          drill_shape, drill ? drill->rotation : 0,
      });
    }

    for (const auto& shape_ref : record.shapes) {
      if (const auto line = lines.find(shape_ref); line != lines.end()) {
        const auto layer = map_graphic_layer(line->second->layer, diagnostics, "$.FootprintLine." + line->second->id);
        if (layer.empty()) continue;
        const auto line_stamp = stamp_or_stable_uuid(line->second->uuid, footprint.name, "line", line->second->id);
        append_footprint_curve_lines(footprint, line->second->shape, curve_maps, line->second->id,
                                    line_stamp, layer, line->second->width, diagnostics, max_curve_segments,
                                    projected_identity_bytes);
      } else if (const auto region = regions.find(shape_ref); region != regions.end()) {
        const auto layer = map_graphic_layer(region->second->layer, diagnostics,
                                             "$.FootprintRegion." + region->second->id);
        if (!layer.empty()) {
          auto projected = detail::project_footprint_regions(*region->second, records, curve_maps,
              footprint.name, diagnostics, max_curve_segments, projected_identity_bytes);
          // 同一源区域可由多个封装引用，也可能因内洞拆片。
          if (!projected.empty() && detail::uses_keepout_layer_alias(*region->second) &&
              warned_keepouts.insert(region->second->id).second)
            diagnostics.push_back(detail::keepout_layer_warning(*region->second));
          for (auto& item : projected) footprint.keepouts.push_back(std::move(item));
        }
      } else if (const auto image = images.find(shape_ref); image != images.end()) {
        auto projected = detail::project_footprint_image(*image->second, records, curve_maps,
            footprint.name, diagnostics, max_curve_segments, projected_identity_bytes);
        for (auto& item : projected) footprint.keepouts.push_back(std::move(item));
      } else if (const auto attr = attributes.find(shape_ref); attr != attributes.end()) {
        const auto found = texts.find(attr->second->text);
        const auto* source = found == texts.end() ? nullptr : found->second;
        const auto font = source ? fonts.find(source->font_definition) : fonts.end();
        auto text = detail::project_footprint_attribute_text(*attr->second, source,
            font == fonts.end() ? nullptr : font->second, footprint, diagnostics, projected_identity_bytes);
        if (!text) continue;
        text->layer = map_graphic_layer(attr->second->layer, diagnostics, "$.FootprintAttribute." + attr->second->id);
        footprint.attributes.push_back({attr->second->id, attr->second->key, attr->second->value,
            text->layer, *text, attr->second->value_visible, attr->second->source_type, attr->second->key_visible});
        if (attr->second->key == "Designator") footprint.reference = attr->second->value;
        else if (record.package_height_max && attr->second->key == detail::kFootprintHeightProperty) {
          if (attr->second->value != *record.package_height_max)
            diagnostics.push_back(blocking("CONFLICTING_FOOTPRINT_PROPERTY",
                "PACKAGE_HEIGHT_MAX 私有字段与同名业务属性值冲突", "$.Footprint." + record.id + ".props"));
        } else footprint.properties.push_back({attr->second->key, attr->second->value});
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


}  // namespace disa_converter
