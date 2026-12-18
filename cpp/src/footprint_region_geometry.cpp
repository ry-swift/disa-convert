#include "footprint_region_geometry.hpp"
#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_face_compatibility.hpp"

#include <algorithm>

namespace disa_converter::detail {
namespace {
constexpr std::string_view kPropertyOnlyOptions[]{"Text", "Region", "Outline", "Image"};

bool native_keepout_option(std::string_view option) {
  for (const auto& rule : kNativeKeepoutRules)
    if (option == rule.option) return true;
  return false;
}

std::size_t identity_after_projection(const FootprintKeepoutIR& region, std::size_t pieces,
                                     std::size_t boundary_edges, std::size_t previous) {
  constexpr std::size_t limit = 128U * 1024U * 1024U;
  auto total = previous;
  const auto charge = [&](std::size_t bytes, std::size_t copies) {
    if (total > limit || (copies && bytes > (limit - total) / copies))
      throw GeometryResourceLimit("区域分片及边界身份复制超过跨封装128MiB预算");
    total += bytes * copies;
  };
  // 同时估计IR、原生节点与逐对象Target绑定，不能等最终编码时才发现长身份放大。
  for (unsigned copy = 0; copy < 3; ++copy) charge(region.id.size(), pieces);
  charge(region.source_stamp ? region.source_stamp->size() : 0, pieces);
  for (unsigned copy = 0; copy < 2; ++copy) charge(region.layer.size(), pieces);
  charge(region.region_type.size(), pieces);
  for (const auto& option : region.prohibited_options) charge(option.size(), pieces);
  charge(256, pieces);
  if (region.region_type == "Keepin") {
    for (unsigned copy = 0; copy < 3; ++copy) charge(region.id.size(), boundary_edges);
    charge(region.source_stamp ? region.source_stamp->size() : 0, boundary_edges);
    for (unsigned copy = 0; copy < 2; ++copy) charge(region.layer.size(), boundary_edges);
    charge(256, boundary_edges);
  }
  return total;
}
}  // namespace
bool supported_region_option(std::string_view option) {
  for (const auto name : kPropertyOnlyOptions)
    if (option == name) return true;
  return native_keepout_option(option);
}

FootprintDiagnostic keepout_layer_warning(const DisaFootprintRegionRecord& region) {
  const auto& options = region.prohibited_options;
  std::string properties;
  for (const auto name : kPropertyOnlyOptions) {
    if (std::find(options.begin(), options.end(), name) == options.end()) continue;
    if (!properties.empty()) properties += "、";
    properties += name;
  }
  std::string message = "已将 KEEPOUT 映射到全层禁布区 Route Keepout / All。";
  message += properties.empty() ? "所列禁止项均已写入原生规则。" : properties + " 仅保留为属性。";
  message += "请在 Genesis 核对层范围和实际禁布效果";
  return {"warning", "FOOTPRINT_KEEPOUT_LAYER_COMPATIBILITY", std::move(message), "$.FootprintRegion." + region.id};
}

const FootprintFillLayer* footprint_fill_layer(std::string_view source_layer) {
  struct Mapping { std::string_view source; FootprintFillLayer target; };
  // 丝印层身份来自原生图形样例，填充复用已有静态zone结构；尚不代表编辑器行为验收。
  static constexpr Mapping mappings[]{
      {"TopLayer", {4, 0, "Etch", "TOP"}},
      {"TopPasteMaskLayer", {7, 195, "Package Geometry", "Pastemask_Top"}},
      {"TopAssemblyLayer", {7, 209, "", "Assembly_Top"}},
      {"TopSilkscreenLayer", {7, 197, "Package Geometry", "Silkscreen_Top"}},
      {"BottomSilkscreenLayer", {7, 196, "Package Geometry", "Silkscreen_Bottom"}},
      {"PinSolderingLayer", {0, 0, {}, {}, true}},
      {"DocumentLayer", {0, 0, {}, {}, true}},
      {"ComponentBodyLayer", {0, 0, {}, {}, true}},
      {"MultipleLayer", {0, 0, {}, {}, true}},
      {"TopSolderMaskLayer", {0, 0, {}, {}, true}},
      {"BottomSolderMaskLayer", {0, 0, {}, {}, true}}};
  for (const auto& mapping : mappings)
    if (mapping.source == source_layer) return &mapping.target;
  return nullptr;
}

std::vector<FootprintKeepoutIR> project_footprint_regions(const DisaFootprintRegionRecord& region,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    const std::string& footprint_name, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_segments, std::size_t& projected_identity_bytes) {
  const auto path = "$.FootprintRegion." + region.id;
  const auto unsupported = [&](std::string message) {
    diagnostics.push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED", std::move(message), path});
    return std::vector<FootprintKeepoutIR>{};
  };
  if (region.region_type != "Fill" && region.region_type != "Keepout" && region.region_type != "Keepin")
    return unsupported("区域类型没有原生或完整属性映射: " + region.region_type);
  const auto* fill_layer = region.region_type == "Fill" ? footprint_fill_layer(region.layer) : nullptr;
  if (region.region_type == "Fill" && !fill_layer)
    return unsupported("此填充层尚无原生填充映射: " + region.layer);
  // 仅归一化禁布区的目标范围，源层名与完整禁止项仍由原始 XML 的语义属性保存。
  const bool alias = uses_keepout_layer_alias(region);
  if (alias && std::none_of(region.prohibited_options.begin(), region.prohibited_options.end(), native_keepout_option))
    return unsupported("KEEPOUT 缺少可执行的原生禁止项，至少需要 Route、Via、Pad 或 Pour 之一");
  if (region.region_type == "Keepout" && !alias && region.layer != "TopLayer" && region.layer != "BottomLayer" &&
      region.layer != "MultipleLayer")
    return unsupported("此Keepout层范围尚无已校准的原生映射: " + region.layer);
  if (region.layer.empty()) return unsupported("区域图层不能为空");
  FootprintKeepoutIR prototype{};
  prototype.id = region.id;
  prototype.source_stamp = stamp_or_stable_uuid(region.uuid, footprint_name,
      region.region_type == "Keepout" ? "keepout" : "region", region.id);
  prototype.layer = alias ? "MultipleLayer" : region.layer;
  prototype.prohibited_options = region.prohibited_options;
  prototype.region_type = region.region_type;
  try {
    if (region.region_type == "Fill" && !region.prohibited_options.empty())
      throw std::runtime_error("Fill区域不能携带禁止选项");
    for (const auto& option : region.prohibited_options)
      if (!supported_region_option(option))
        throw std::runtime_error("区域携带未声明的禁止选项: " + option);
    const auto polygon = std::find_if(records.polygons.begin(), records.polygons.end(),
        [&](const auto& item) { return item.id == region.shape; });
    const bool graphic_fill = region.region_type == "Fill" && graphic_fill_layer(region.layer) &&
        polygon != records.polygons.end() && polygon->holes.empty();
    if (graphic_fill && empty_axis_fill(polygon->outline, maps)) {
      diagnostics.push_back({"warning", "DISA_ZERO_AREA_GRAPHIC_FILL",
          "图形填充由严格共轴闭合直线构成，面积为零；不生成虚构面积，原始对象及引用保留", path});
      return {};
    }
    if (region.region_type != "Keepin" && !(fill_layer && fill_layer->polygon) &&
        polygon != records.polygons.end() && polygon->holes.empty()) {
      if (const auto circle = maps.circles.find(polygon->outline); circle != maps.circles.end()) {
        (void)circle_point(circle->second->center, circle->second->radius, 0);
        validate_target_circle(circle->second->radius);
        prototype.shape = "Circle";
        prototype.center = circle->second->center;
        prototype.radius = circle->second->radius;
        projected_identity_bytes = identity_after_projection(prototype, 1, 0, projected_identity_bytes);
        return {std::move(prototype)};
      }
    }
    std::size_t work = kGeometryMaxWork;
    std::optional<DisaSymbolPolycurveRecord> retraced;
    if (region.region_type == "Fill" && polygon != records.polygons.end() && polygon->holes.empty())
      retraced = covered_retrace(polygon->outline, maps);
    if (!retraced && graphic_fill) retraced = cancel_graphic_retrace(polygon->outline, maps);
    std::optional<DisaSymbolMaps> compatible_maps;
    if (retraced) {
      compatible_maps = maps;
      compatible_maps->polycurves[retraced->id] = &*retraced;
    }
    const auto& projection_maps = compatible_maps ? *compatible_maps : maps;
    auto loops = graphic_fill ? split_graphic_loops(polygon->outline, projection_maps, max_segments, work) : std::nullopt;
    const auto face = loops ? DisaFaceGeometry{} : sample_disa_face(region.shape, records, projection_maps, max_segments, work);
    if (face.seams_normalized) diagnostics.push_back({"warning", "DISA_COMPUTED_SEAM",
        "按面闭合语义在原机器误差界内统一派生圆弧接点，原始参数及引用保留", path});
    if (retraced) diagnostics.push_back({"warning", "DISA_COVERED_RETRACE",
        "消去已证明不改变填充面积的严格反向回走，保留原对象及引用，剩余闭环通过简单面校验", path});
    auto pieces = loops ? std::move(*loops) : region.region_type == "Keepin"
        ? std::vector<std::vector<Point2D>>{face.outline} : decompose_disa_face(face, max_segments, work);
    if (loops) diagnostics.push_back({"warning", "DISA_GRAPHIC_FILL_LOOPS",
        "仅单点相接且无重叠的图形填充闭环分别输出原生面，保留同一源对象归属", path});
    if (region.region_type == "Keepin")
      pieces.insert(pieces.end(), face.holes.begin(), face.holes.end());
    std::size_t boundary_edges = 0;
    for (const auto& piece : pieces) boundary_edges += piece.size() - 1;
    const auto projected_bytes = identity_after_projection(prototype, pieces.size(), boundary_edges,
                                                           projected_identity_bytes);
    std::vector<FootprintKeepoutIR> result;
    result.reserve(pieces.size());
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      auto projected = prototype;
      projected.shape = "Polygon";
      projected.outline = std::move(pieces[i]);
      if (pieces.size() > 1) projected.source_stamp = derived_stamp(prototype.source_stamp, std::to_string(i));
      result.push_back(std::move(projected));
    }
    if (face.approximated) diagnostics.push_back({"warning", "FOOTPRINT_DRAWING_APPROXIMATED",
        "区域曲线按不超过0.001mm的轮廓误差离散，并校验孔洞与量化后拓扑", path});
    projected_identity_bytes = projected_bytes;
    return result;
  } catch (const GeometryPrecisionLimit& error) {
    diagnostics.push_back({"blocking", "TARGET_PRECISION_LIMIT", error.what(), path});
  } catch (const GeometryResourceLimit& error) {
    diagnostics.push_back({"blocking", "RESOURCE_LIMIT_EXCEEDED", error.what(), path});
  } catch (const GeometryUnsupported& error) {
    diagnostics.push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED", error.what(), path});
  } catch (const std::exception& error) {
    diagnostics.push_back({"blocking", "INVALID_FOOTPRINT_GEOMETRY", error.what(), path});
  }
  return {};
}
}  // namespace disa_converter::detail
