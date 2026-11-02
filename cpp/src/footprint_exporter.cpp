#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_semantics.hpp"
#include "disa_geometry.hpp"
#include "disa_text_effects.hpp"
#include "footprint_geometry.hpp"
#include "footprint_region_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace disa_converter {
namespace {

FootprintDiagnostic blocking(std::string code, std::string message) {
  return {"blocking", std::move(code), std::move(message), "export"};
}

bool has_unsupported_padstack(const FootprintPackageIR& package) {
  const auto supported_shape = [](std::string_view shape) {
    return shape.empty() || shape == "rect" || shape == "circle" || shape == "square" || shape == "oval" ||
           shape == "chamferedrect" || shape == "custom";
  };
  // gpadstack 以百万分之一毫米整数序列化，避免舍入成零或整数转换溢出。
  const auto raw_point = [](const Point2D& point) {
    return std::isfinite(point.x) && std::isfinite(point.y) &&
           std::abs(point.x) <= 1e9 && std::abs(point.y) <= 1e9;
  };
  const auto positive_size = [&](const Point2D& size) {
    return raw_point(size) && size.x >= 0.000001 && size.y >= 0.000001;
  };
  const auto shape_size = [&](std::string_view shape, Point2D size) {
    return positive_size(size) && ((shape != "circle" && shape != "square") ||
                                   std::abs(size.x - size.y) <= 1e-12);
  };
  const auto drill_size = [&](FootprintDrillShape shape, Point2D size, double rotation) {
    return !detail::drill_shape_name(shape).empty() && std::isfinite(rotation) && positive_size(size) &&
           (shape != FootprintDrillShape::Circle || std::abs(size.x - size.y) <= 1e-12);
  };
  const auto valid_chamfer = [](const auto& shape) {
    if (shape.shape != "chamferedrect") return shape.chamfer_radius == 0;
    return std::isfinite(shape.chamfer_radius) && shape.chamfer_radius >= 0.000001 &&
           shape.chamfer_radius <= std::min(shape.size.x, shape.size.y) / 2 &&
           2 * std::round(shape.chamfer_radius * 1000000.0) <=
               std::min(std::round(shape.size.x * 1000000.0), std::round(shape.size.y * 1000000.0));
  };
  const auto valid_outline = [&](const auto& shape) {
    if (!shape.contours.empty()) return false;
    if (shape.shape != "custom") return shape.outline.empty();
    return shape.rotation == 0 && shape.outline.size() >= 4 &&
        std::all_of(shape.outline.begin(), shape.outline.end(), raw_point);
  };
  const auto valid_approximation = [](const auto& shape) {
    return std::isfinite(shape.approximation_error_mm) && shape.approximation_error_mm >= 0 &&
        (shape.shape == "custom" ? shape.approximation_error_mm <= 0.0009 :
         shape.approximation_error_mm <= detail::kPadApproximationTolerance &&
         (shape.approximation_error_mm == 0 || shape.shape == "circle" || shape.shape == "oval"));
  };
  const auto copper_layer = [](std::string_view layer) {
    return layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu";
  };
  const auto supported_layer = [](std::string_view layer) {
    return layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu" || layer == "F.Mask" ||
           layer == "B.Mask" || layer == "*.Mask" || layer == "F.Paste" || layer == "B.Paste";
  };
  const auto has_copper = [&](const FootprintPadStackIR& stack) {
    if (!stack.layer_shapes.empty()) {
      return std::any_of(stack.layer_shapes.begin(), stack.layer_shapes.end(), [&](const auto& layer) {
        return layer.regular_present && copper_layer(layer.layer) && positive_size(layer.size);
      });
    }
    return positive_size(stack.size) && std::any_of(stack.layers.begin(), stack.layers.end(), copper_layer);
  };

  for (const auto& footprint : package.footprints) {
    std::unordered_map<std::string, std::size_t> stack_indices;
    for (std::size_t index = 0; index < footprint.pad_stacks.size(); ++index) {
      const auto& stack = footprint.pad_stacks[index];
      if (!supported_shape(stack.shape) ||
          ((stack.shape == "chamferedrect" || stack.shape == "custom") && stack.layer_shapes.empty())) return true;
      for (const auto& layer : stack.layers) if (!supported_layer(layer)) return true;
      for (const auto& layer : stack.layer_shapes) {
        if (!layer.regular_present && !layer.thermal_pad && !layer.anti_pad) return true;
        if (!supported_layer(layer.layer) ||
            (layer.regular_present && (!supported_shape(layer.shape) || !shape_size(layer.shape, layer.size) ||
                                       !raw_point(layer.offset) || !std::isfinite(layer.rotation) ||
                                       !valid_chamfer(layer) || !valid_outline(layer) || !valid_approximation(layer)))) return true;
        for (const auto* negative : {&layer.thermal_pad, &layer.anti_pad})
          if (*negative) {
            const auto& shape = **negative;
            if (!copper_layer(layer.layer) || !supported_shape(shape.shape) ||
                !shape_size(shape.shape, shape.size) || !raw_point(shape.offset) ||
                !std::isfinite(shape.rotation) || !valid_chamfer(shape)) return true;
            if (shape.shape == "custom") {
              if (negative != &layer.thermal_pad || !shape.outline.empty() || shape.contours.empty() ||
                  shape.rotation != 0 || !std::isfinite(shape.approximation_error_mm) ||
                  shape.approximation_error_mm < 0 || shape.approximation_error_mm > 0.00035) return true;
              for (const auto& ring : shape.contours)
                if (ring.size() < 4 || !std::all_of(ring.begin(), ring.end(), raw_point)) return true;
            } else if (!valid_outline(shape) || shape.approximation_error_mm != 0) return true;
          }
      }
      if (stack.layer_shapes.empty() && (stack.layers.empty() || !shape_size(stack.shape, stack.size))) return true;
      const bool requires_drill = stack.type == "through-pin" || stack.type == "thru_hole" ||
                                  stack.type == "np_thru_hole" || stack.type == "slot";
      if ((stack.drill_size && (!drill_size(stack.drill_shape, *stack.drill_size, stack.drill_rotation) ||
                               !raw_point(stack.drill_offset))) ||
          (requires_drill && !stack.drill_size) || (stack.drill_size && !has_copper(stack))) return true;
      // 校验沿用 vector 中最早的名称或 ID 匹配，不采用导出的名称优先规则。
      stack_indices.emplace(stack.name, index);
      stack_indices.emplace(stack.id, index);
    }
    for (const auto& pad : footprint.pads) {
      if (!supported_shape(pad.shape) ||
          (pad.type != "smd" && pad.type != "thru_hole" && pad.type != "np_thru_hole")) return true;
      if (!raw_point({pad.at.x, pad.at.y}) || !std::isfinite(pad.at.rotation)) return true;
      for (const auto& layer : pad.layers) if (!supported_layer(layer)) return true;
      const auto found = pad.pad_stack.empty() ? stack_indices.end() : stack_indices.find(pad.pad_stack);
      const auto* stack = found == stack_indices.end() ? nullptr : &footprint.pad_stacks[found->second];
      if (!stack && (pad.layers.empty() || !shape_size(pad.shape, pad.size) || pad.shape == "chamferedrect" || pad.shape == "custom")) return true;
      const auto drill = stack ? stack->drill_size : pad.drill_size;
      const auto hole_shape = stack ? stack->drill_shape : pad.drill_shape;
      const auto hole_rotation = stack ? stack->drill_rotation : pad.drill_rotation;
      if ((drill && !drill_size(hole_shape, *drill, hole_rotation)) ||
          ((pad.type == "thru_hole" || pad.type == "np_thru_hole") && !drill)) return true;
      FootprintPadStackIR fallback{};
      if (!stack) {
        fallback.size = pad.size;
        fallback.shape = pad.shape;
        fallback.drill_size = drill;
        fallback.layers = pad.layers;
        fallback.drill_shape = hole_shape;
        fallback.drill_rotation = hole_rotation;
      }
      const auto frame = detail::common_pad_stack_frame(stack ? *stack : fallback);
      if (!frame) return true;
      constexpr double degrees_per_radian = 57.2957795130823208768;
      const auto angle = pad.at.rotation / degrees_per_radian;
      if (!raw_point({pad.at.x + std::cos(angle) * frame->center.x - std::sin(angle) * frame->center.y,
                      pad.at.y + std::sin(angle) * frame->center.x + std::cos(angle) * frame->center.y}) ||
          !std::isfinite(pad.at.rotation + frame->rotation * degrees_per_radian)) return true;
      if (drill && !(!stack
                         ? positive_size(pad.size) && std::any_of(pad.layers.begin(), pad.layers.end(), copper_layer)
                         : has_copper(*stack))) return true;
    }
  }
  return false;
}

}  // namespace

GftpExportResult export_gftp(const FootprintPackageIR& package, bool trailing_newline) {
  GftpExportResult result;
  if (package.footprints.empty()) {
    result.diagnostics.push_back(blocking("EMPTY_FOOTPRINT_PACKAGE", "Footprint export requires one footprint."));
    return result;
  }
  for (const auto& footprint : package.footprints) {
    for (const auto& attribute : footprint.attributes)
      if (!detail::supported_text_align(attribute.text.align)) {
        result.diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "此文字对齐方式尚无经证实的 GFTP 映射"));
        return result;
      }
    for (const auto& keepout : footprint.keepouts) {
      const bool fill = keepout.region_type == "Fill";
      if (fill && !keepout.prohibited_options.empty()) {
        result.diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", "Fill区域不能携带禁止选项"));
        return result;
      }
      const bool supported_layer = fill
          ? detail::footprint_fill_layer(keepout.layer) != nullptr
          : keepout.region_type == "Keepin" ? keepout.layer.find_first_not_of(" \t\r\n") != std::string::npos
          : keepout.layer == "TopLayer" || keepout.layer == "BottomLayer" || keepout.layer == "MultipleLayer";
      if (!supported_layer ||
          (keepout.region_type != "Fill" && keepout.region_type != "Keepout" && keepout.region_type != "Keepin") ||
          (keepout.shape != "Circle" && keepout.shape != "Polygon") ||
          std::any_of(keepout.prohibited_options.begin(), keepout.prohibited_options.end(), [](const auto& option) {
            return option != "Route" && option != "Via" && option != "Pad" && option != "Pour" &&
                   option != "Text" && option != "Region" && option != "Outline" && option != "Image";
          })) {
        result.diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED", "此区域层范围、类型、边界或规则尚无映射"));
        return result;
      }
      try {
        if (keepout.shape == "Circle") {
          (void)detail::circle_point(keepout.center, keepout.radius, 0);
          detail::validate_target_circle(keepout.radius);
        } else detail::validate_simple_polygon(keepout.outline);
      } catch (const detail::GeometryPrecisionLimit& error) {
        result.diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what()));
        return result;
      } catch (const detail::GeometryResourceLimit& error) {
        result.diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what()));
        return result;
      } catch (const std::exception& error) {
        result.diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what()));
        return result;
      }
    }
  }
  for (const auto& footprint : package.footprints)
    for (const auto& stack : footprint.pad_stacks) {
      if (!detail::common_pad_stack_frame(stack)) {
        result.diagnostics.push_back(blocking("TARGET_SEMANTICS_UNCONFIRMED",
            "焊盘非圆层旋转轴不共轴或基准非有限，不能丢弃后成功"));
        return result;
      }
      for (const auto& layer : stack.layer_shapes) {
        if (!layer.regular_present) {
          result.diagnostics.push_back({"warning", "FOOTPRINT_NEGATIVE_LAYER_COMPATIBILITY",
              "焊盘栈 " + stack.id + " 的 " + layer.layer +
                  " 仅含负片，以 regularpad none 保留空正铜及独立负片；Genesis 导入未验证", "export"});
        }
      }
    }
  if (has_unsupported_padstack(package)) {
    result.diagnostics.push_back(
        blocking("UNSUPPORTED_GFTP_PADSTACK", "GFTP encountered an unsupported pad shape, type, or layer mapping."));
    return result;
  }
  try {
    result.content = serialize_gftp(package, trailing_newline);
    validate_s_expr_document(result.content, detail::conversion_read_limits(result.content.size()));
  } catch (const detail::GeometryPrecisionLimit& error) {
    result.diagnostics.push_back(blocking("TARGET_PRECISION_LIMIT", error.what()));
    result.content.clear();
    return result;
  } catch (const detail::GeometryResourceLimit& error) {
    result.diagnostics.push_back(blocking("RESOURCE_LIMIT_EXCEEDED", error.what()));
    result.content.clear();
    return result;
  } catch (const SExprParseError& error) {
    result.diagnostics.push_back(blocking("GENERATED_GFTP_INVALID", error.what()));
    return result;
  } catch (const std::runtime_error& error) {
    result.diagnostics.push_back(blocking("INVALID_FOOTPRINT_GEOMETRY", error.what()));
    result.content.clear();
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace disa_converter
