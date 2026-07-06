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
