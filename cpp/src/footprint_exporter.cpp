#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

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
    return shape.empty() || shape == "rect" || shape == "circle" || shape == "square" || shape == "oval";
  };
  // gpadstack 以百万分之一毫米整数序列化，避免舍入成零或整数转换溢出。
  const auto raw_point = [](const Point2D& point) {
    return std::isfinite(point.x) && std::isfinite(point.y) &&
           std::abs(point.x) <= 1e9 && std::abs(point.y) <= 1e9;
  };
  const auto positive_size = [&](const Point2D& size) {
    return raw_point(size) && size.x >= 0.000001 && size.y >= 0.000001;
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
        return copper_layer(layer.layer) && positive_size(layer.size);
      });
    }
    return positive_size(stack.size) && std::any_of(stack.layers.begin(), stack.layers.end(), copper_layer);
  };

  for (const auto& footprint : package.footprints) {
    std::unordered_map<std::string, std::size_t> stack_indices;
    for (std::size_t index = 0; index < footprint.pad_stacks.size(); ++index) {
      const auto& stack = footprint.pad_stacks[index];
      if (!supported_shape(stack.shape)) return true;
      for (const auto& layer : stack.layers) if (!supported_layer(layer)) return true;
      for (const auto& layer : stack.layer_shapes) {
        if (!supported_layer(layer.layer) || !supported_shape(layer.shape) || !positive_size(layer.size) ||
            !raw_point(layer.offset)) return true;
      }
      if (stack.layer_shapes.empty() && (stack.layers.empty() || !positive_size(stack.size))) return true;
      const bool requires_drill = stack.type == "through-pin" || stack.type == "thru_hole" ||
                                  stack.type == "np_thru_hole";
      if ((stack.drill_size && !positive_size(*stack.drill_size)) ||
          (requires_drill && !stack.drill_size) || (stack.drill_size && !has_copper(stack))) return true;
      // 校验沿用 vector 中最早的名称或 ID 匹配，不采用导出的名称优先规则。
      stack_indices.emplace(stack.name, index);
      stack_indices.emplace(stack.id, index);
    }
    for (const auto& pad : footprint.pads) {
      if (!supported_shape(pad.shape) ||
          (pad.type != "smd" && pad.type != "thru_hole" && pad.type != "np_thru_hole")) return true;
      for (const auto& layer : pad.layers) if (!supported_layer(layer)) return true;
      const auto found = pad.pad_stack.empty() ? stack_indices.end() : stack_indices.find(pad.pad_stack);
      const auto* stack = found == stack_indices.end() ? nullptr : &footprint.pad_stacks[found->second];
      if (!stack && (pad.layers.empty() || !positive_size(pad.size))) return true;
      const auto drill = stack ? stack->drill_size : pad.drill_size;
      if ((drill && !positive_size(*drill)) ||
          ((pad.type == "thru_hole" || pad.type == "np_thru_hole") && !drill)) return true;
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
  if (has_unsupported_padstack(package)) {
    result.diagnostics.push_back(
        blocking("UNSUPPORTED_GFTP_PADSTACK", "GFTP encountered an unsupported pad shape, type, or layer mapping."));
    return result;
  }
  result.content = serialize_gftp(package, trailing_newline);
  try {
    validate_s_expr_document(result.content);
  } catch (const SExprParseError& error) {
    result.diagnostics.push_back(blocking("GENERATED_GFTP_INVALID", error.what()));
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace disa_converter
