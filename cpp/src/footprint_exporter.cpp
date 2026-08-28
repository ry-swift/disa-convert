#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>

namespace disa_converter {
namespace {

FootprintDiagnostic blocking(std::string code, std::string message) {
  return {"blocking", std::move(code), std::move(message), "export"};
}

bool has_unplated_drill(const FootprintPackageIR& package) {
  for (const auto& footprint : package.footprints) {
    for (const auto& stack : footprint.pad_stacks) {
      if (!stack.drill_plated || stack.type == "np_thru_hole") return true;
    }
    for (const auto& pad : footprint.pads) {
      if (pad.type == "np_thru_hole") return true;
    }
  }
  return false;
}

bool has_unsupported_padstack(const FootprintPackageIR& package) {
  const auto supported_shape = [](std::string_view shape) {
    return shape.empty() || shape == "rect" || shape == "circle" || shape == "square" || shape == "oval";
  };
  const auto positive_size = [](const Point2D& size) { return size.x > 0.0 && size.y > 0.0; };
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
    for (const auto& stack : footprint.pad_stacks) {
      if (!supported_shape(stack.shape)) return true;
      for (const auto& layer : stack.layers) if (!supported_layer(layer)) return true;
      for (const auto& layer : stack.layer_shapes) {
        if (!supported_layer(layer.layer) || !supported_shape(layer.shape) || !positive_size(layer.size)) return true;
      }
      if (stack.layer_shapes.empty() && (stack.layers.empty() || !positive_size(stack.size))) return true;
      const bool requires_drill = stack.type == "through-pin" || stack.type == "thru_hole";
      if ((stack.drill_diameter && *stack.drill_diameter <= 0.0) ||
          (requires_drill && !stack.drill_diameter) || (stack.drill_diameter && !has_copper(stack))) return true;
    }
    for (const auto& pad : footprint.pads) {
      if (!supported_shape(pad.shape) ||
          (pad.type != "smd" && pad.type != "thru_hole" && pad.type != "np_thru_hole")) return true;
      for (const auto& layer : pad.layers) if (!supported_layer(layer)) return true;
      auto stack = std::find_if(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& item) {
        return !pad.pad_stack.empty() && (item.name == pad.pad_stack || item.id == pad.pad_stack);
      });
      if (stack == footprint.pad_stacks.end() && (pad.layers.empty() || !positive_size(pad.size))) return true;
      const auto drill = stack == footprint.pad_stacks.end() ? pad.drill_diameter : stack->drill_diameter;
      if ((drill && *drill <= 0.0) || (pad.type == "thru_hole" && !drill)) return true;
      if (drill && !(stack == footprint.pad_stacks.end()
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
  if (has_unplated_drill(package)) {
    result.diagnostics.push_back(
        blocking("UNSUPPORTED_GFTP_DRILL_PLATING", "GFTP does not have a verified mapping for unplated drills."));
    return result;
  }
  if (has_unsupported_padstack(package)) {
    result.diagnostics.push_back(
        blocking("UNSUPPORTED_GFTP_PADSTACK", "GFTP encountered an unsupported pad shape, type, or layer mapping."));
    return result;
  }
  result.content = serialize_gftp(package, trailing_newline);
  try {
    (void)parse_s_expr_document(result.content);
  } catch (const SExprParseError& error) {
    result.diagnostics.push_back(blocking("GENERATED_GFTP_INVALID", error.what()));
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace disa_converter
