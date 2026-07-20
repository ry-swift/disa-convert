#include "kicad_interop/footprint.hpp"

#include <algorithm>
#include <cctype>

namespace kicad_interop {
namespace {

std::string sanitize_base_name(std::string name) {
  if (name.empty()) name = "footprint";
  for (char& ch : name) {
    const auto byte = static_cast<unsigned char>(ch);
    if (!std::isalnum(byte) && ch != '-' && ch != '_' && ch != '.') ch = '_';
  }
  name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
  return name.empty() ? "footprint" : name;
}

std::string artifact_base_name(const FootprintPackageIR& package, const std::optional<std::string>& requested) {
  if (requested) return sanitize_base_name(*requested);
  return sanitize_base_name(package.footprints.empty() ? "footprint" : package.footprints.front().name);
}

FootprintDiagnostic blocking(std::string code, std::string message) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = "export"};
}

bool has_blocking(const std::vector<FootprintDiagnostic>& diagnostics) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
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

bool has_unsupported_gftp_padstack(const FootprintPackageIR& package) {
  const auto supported_shape = [](std::string_view shape) {
    return shape.empty() || shape == "rect" || shape == "circle" || shape == "square" || shape == "oval";
  };
  const auto positive_size = [](const KicadPoint& size) { return size.x > 0.0 && size.y > 0.0; };
  const auto copper_layer = [](std::string_view layer) {
    return layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu";
  };
  const auto supported_layer = [](std::string_view layer) {
    return layer == "F.Cu" || layer == "B.Cu" || layer == "*.Cu" || layer == "F.Mask" ||
           layer == "B.Mask" || layer == "*.Mask" || layer == "F.Paste" || layer == "B.Paste";
  };
  const auto stack_has_copper_geometry = [&](const FootprintPadStackIR& stack) {
    if (!stack.layer_shapes.empty()) {
      return std::any_of(stack.layer_shapes.begin(), stack.layer_shapes.end(), [&](const auto& layer) {
        return copper_layer(layer.layer) && positive_size(layer.size);
      });
    }
    return positive_size(stack.size) &&
           std::any_of(stack.layers.begin(), stack.layers.end(), copper_layer);
  };
  for (const auto& footprint : package.footprints) {
    for (const auto& stack : footprint.pad_stacks) {
      if (!supported_shape(stack.shape)) return true;
      for (const auto& layer : stack.layers) {
        if (!supported_layer(layer)) return true;
      }
      for (const auto& layer : stack.layer_shapes) {
        if (!supported_layer(layer.layer) || !supported_shape(layer.shape) || !positive_size(layer.size)) return true;
      }
      if (stack.layer_shapes.empty() && (stack.layers.empty() || !positive_size(stack.size))) return true;
      const bool requires_drill = stack.type == "through-pin" || stack.type == "thru_hole";
      if ((stack.drill_diameter && *stack.drill_diameter <= 0.0) ||
          (requires_drill && !stack.drill_diameter) ||
          (stack.drill_diameter && !stack_has_copper_geometry(stack))) return true;
    }
    for (const auto& pad : footprint.pads) {
      if (!supported_shape(pad.shape) ||
          (pad.type != "smd" && pad.type != "thru_hole" && pad.type != "np_thru_hole")) return true;
      for (const auto& layer : pad.layers) {
        if (!supported_layer(layer)) return true;
      }
      auto stack = std::find_if(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& item) {
        const auto& name = item.name.empty() ? item.id : item.name;
        return !pad.pad_stack.empty() && name == pad.pad_stack;
      });
      if (stack == footprint.pad_stacks.end()) {
        stack = std::find_if(footprint.pad_stacks.begin(), footprint.pad_stacks.end(), [&](const auto& item) {
          return !pad.pad_stack.empty() && item.id == pad.pad_stack;
        });
      }
      if (stack == footprint.pad_stacks.end() && (pad.layers.empty() || !positive_size(pad.size))) return true;
      const auto drill = stack == footprint.pad_stacks.end() ? pad.drill_diameter : stack->drill_diameter;
      if ((drill && *drill <= 0.0) || (pad.type == "thru_hole" && !drill)) return true;
      if (drill) {
        const bool has_copper = stack == footprint.pad_stacks.end()
                                    ? positive_size(pad.size) &&
                                          std::any_of(pad.layers.begin(), pad.layers.end(), copper_layer)
                                    : stack_has_copper_geometry(*stack);
        if (!has_copper) return true;
      }
    }
  }
  return false;
}

std::optional<std::string> same_format_lossless_content(std::string_view format,
                                                        const FootprintExportOptions& options) {
  if (!options.lossless_source || options.lossless_source->format_id != format) return std::nullopt;
  return options.lossless_source->content;
}

std::string first_diagnostic_summary(const DisaFootprintPackage& package) {
  if (package.diagnostics.empty()) return "no parser diagnostic";
  const auto& diagnostic = package.diagnostics.front();
  return diagnostic.code + ": " + diagnostic.message;
}

}  // namespace

FootprintExportResult export_footprint_artifacts(const KicadFootprintAst& ast, const FootprintPackageIR& package,
                                                 const FootprintExportOptions& options) {
  FootprintExportResult result;
  const auto base = artifact_base_name(package, options.filename);
  if (package.footprints.empty()) {
    result.diagnostics.push_back(blocking("EMPTY_FOOTPRINT_PACKAGE", "Footprint export requires one footprint."));
    return result;
  }

  // 每种输出都立即走对应 parser 重读。这样 stdout 不会交付语法已坏的 `.kicad_mod` 或 DFOO artifact，
  // 也避免 source-preserving 路线在换行策略外意外改坏文档。
  for (const auto& format : options.formats) {
    if (format == "footprint-ir-json") {
      result.artifacts.push_back({base + ".json", format, "footprint",
                                  serialize_footprint_ir_json(package, options.space, options.trailing_newline)});
    } else if (format == "kicad-footprint") {
      const auto content = serialize_kicad_footprint(ast, package, options.trailing_newline);
      (void)parse_kicad_footprint(parse_s_expr_document(content));
      result.artifacts.push_back({base + ".kicad_mod", format, "footprint", content});
    } else if (format == "gftp-footprint") {
      if (has_unplated_drill(package)) {
        result.diagnostics.push_back(blocking(
            "UNSUPPORTED_GFTP_DRILL_PLATING",
            "GFTP export does not have a verified Genesis mapping for unplated drills."));
        continue;
      }
      if (has_unsupported_gftp_padstack(package)) {
        result.diagnostics.push_back(blocking(
            "UNSUPPORTED_GFTP_PADSTACK",
            "GFTP export encountered an unverified pad shape, pad type, or layer mapping."));
        continue;
      }
      const auto content =
          serialize_gftp_footprint_from_ir(package, options.trailing_newline, options.lossless_source);
      (void)parse_s_expr_document(content);
      result.artifacts.push_back({base + ".gftp", format, "footprint", content});
    } else if (format == "disa-json-dfoo") {
      auto content = same_format_lossless_content(format, options).value_or(
          serialize_disa_footprint_package_json(package, options.space, options.trailing_newline,
                                                options.lossless_source));
      const auto reparsed = parse_disa_footprint_package_json(content);
      if (has_blocking_footprint_diagnostic(reparsed)) {
        result.diagnostics.push_back(blocking("DFOO_JSON_REPARSE_FAILED",
                                              "Generated JSON DFOO did not reparse: " +
                                                  first_diagnostic_summary(reparsed)));
        continue;
      }
      result.artifacts.push_back({base + ".json.dfoo", format, "footprint", content});
    } else if (format == "disa-xml-dfoo") {
      auto content = same_format_lossless_content(format, options).value_or(
          serialize_disa_footprint_package_xml(package, options.trailing_newline, options.lossless_source));
      const auto reparsed = parse_disa_footprint_package_xml(content);
      if (has_blocking_footprint_diagnostic(reparsed)) {
        result.diagnostics.push_back(blocking("DFOO_XML_REPARSE_FAILED",
                                              "Generated XML DFOO did not reparse: " +
                                                  first_diagnostic_summary(reparsed)));
        continue;
      }
      result.artifacts.push_back({base + ".xml.dfoo", format, "footprint", content});
    } else {
      result.diagnostics.push_back(blocking("UNSUPPORTED_FOOTPRINT_EXPORT",
                                            "Unsupported footprint export format: " + format));
    }
  }
  result.ok = !has_blocking(result.diagnostics);
  return result;
}

}  // namespace kicad_interop
