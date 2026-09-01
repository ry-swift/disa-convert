#include "disa_converter/converter.hpp"

#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/formats.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"

#include <algorithm>
#include <iterator>

namespace disa_converter {
namespace {

Diagnostic diagnostic_from(const DisaDiagnostic& diagnostic) {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) message += " (" + diagnostic.path + ")";
  return {diagnostic.severity, diagnostic.code, std::move(message), "parser"};
}

Diagnostic diagnostic_from(const FootprintDiagnostic& diagnostic, std::string category = "parser") {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) message += " (" + diagnostic.path + ")";
  return {diagnostic.severity, diagnostic.code, std::move(message), std::move(category)};
}

bool has_blocking(const std::vector<Diagnostic>& diagnostics) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [](const Diagnostic& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

void fill_footprint_metrics(ConversionMetrics& metrics, const FootprintPackageIR& package) {
  metrics.footprint_count += package.footprints.size();
  for (const auto& footprint : package.footprints) {
    metrics.pad_count += footprint.pads.size();
    metrics.graphic_count += footprint.lines.size() + footprint.attributes.size();
  }
}

CliResult convert_symbol(const ConversionRequest& request, std::string_view source, std::string_view input_format,
                         std::string_view output_format) {
  CliResult result;
  result.format_id = std::string(input_format);
  result.kind = "symbol-library";
  result.metrics.source_bytes = request.source_bytes == 0U ? source.size() : request.source_bytes;

  SymbolLibraryIR library;
  auto parse_one = [&](std::string_view content, std::string_view file_name) {
    const auto package = parse_disa_symbol_package_xml(content);
    for (const auto& diagnostic : package.diagnostics) {
      auto converted = diagnostic_from(diagnostic);
      if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    if (has_blocking_disa_diagnostic(package)) return;
    auto parsed = to_symbol_library_ir(package);
    library.symbols.insert(library.symbols.end(), std::make_move_iterator(parsed.symbols.begin()),
                           std::make_move_iterator(parsed.symbols.end()));
  };

  if (request.batch_files.empty()) parse_one(source, {});
  else for (const auto& file : request.batch_files) parse_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics) || library.symbols.empty()) {
    if (result.diagnostics.empty()) {
      result.diagnostics.push_back({"blocking", "EMPTY_SYMBOL_LIBRARY", "DISA input contains no symbols.", "parser"});
    }
    return result;
  }
  result.metrics.symbol_count = library.symbols.size();
  const std::string content = serialize_gsym(library);
  try {
    (void)parse_s_expr_document(content);
  } catch (const SExprParseError& error) {
    result.diagnostics.push_back({"blocking", "GENERATED_GSYM_INVALID", error.what(), "export"});
    return result;
  }
  const std::string base = request.batch_files.empty()
                               ? default_artifact_base(request.input_name, input_format)
                               : request.input_directory_name.value_or("symbols");
  result.artifacts.push_back({base + ".gsym", std::string(output_format), "symbol-library", content});
  result.ok = true;
  result.exit_code = 0;
  return result;
}

CliResult convert_footprint(const ConversionRequest& request, std::string_view source, std::string_view input_format,
                            std::string_view output_format) {
  CliResult result;
  result.format_id = std::string(input_format);
  result.kind = "footprint";
  result.metrics.source_bytes = request.source_bytes == 0U ? source.size() : request.source_bytes;
  std::vector<Artifact> artifacts;

  auto convert_one = [&](std::string_view content, std::string_view file_name) {
    const auto package = parse_disa_footprint_package_xml(content);
    for (const auto& diagnostic : package.diagnostics) {
      auto converted = diagnostic_from(diagnostic);
      if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    if (has_blocking_footprint_diagnostic(package)) return;
    const std::string base = default_artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    auto projected = package.ir;
    if (projected.footprints.empty()) {
      result.diagnostics.push_back({"blocking", "EMPTY_FOOTPRINT_PACKAGE",
                                    "DISA input contains no footprints.", "parser"});
      return;
    }
    if (projected.footprints.size() > 1U) {
      result.diagnostics.push_back({"blocking", "MULTIPLE_FOOTPRINTS_UNSUPPORTED",
                                    "One GFTP artifact can represent exactly one footprint.", "projector"});
      return;
    }
    const auto exported = export_gftp(projected);
    if (!exported.ok) {
      for (const auto& diagnostic : exported.diagnostics) {
        auto converted = diagnostic_from(diagnostic, "export");
        if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
        result.diagnostics.push_back(std::move(converted));
      }
      return;
    }
    fill_footprint_metrics(result.metrics, projected);
    artifacts.push_back({base + ".gftp", std::string(output_format), "footprint", exported.content});
  };

  if (request.batch_files.empty()) convert_one(source, {});
  else for (const auto& file : request.batch_files) convert_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics)) {
    return result;
  }
  if (artifacts.empty()) {
    result.diagnostics.push_back({"blocking", "EMPTY_FOOTPRINT_PACKAGE", "DISA input contains no footprints.", "parser"});
    return result;
  }
  result.artifacts = std::move(artifacts);
  result.ok = true;
  result.exit_code = 0;
  return result;
}

}  // namespace

CliResult run_conversion(const ConversionRequest& request, std::string_view source) {
  constexpr std::size_t max_bytes = 5U * 1024U * 1024U;
  if (request.batch_files.empty() && source.size() > max_bytes) {
    auto result = argument_error_result("DISA input exceeds the 5 MiB parser limit.");
    result.exit_code = 1;
    result.metrics.source_bytes = source.size();
    result.diagnostics.front().code = "DISA_INPUT_TOO_LARGE";
    result.diagnostics.front().category = "parser";
    return result;
  }
  if (is_retired_json_input_format(request.input_format)) {
    return argument_error_result(std::string(kJsonDisaRetiredMessage));
  }
  if (!is_supported_input_format(request.input_format)) {
    return argument_error_result("Unsupported --input-format value: " + request.input_format);
  }
  if (!is_supported_output_format(request.output_format)) {
    return argument_error_result("Unsupported --format value: " + request.output_format);
  }

  std::string input_format = request.input_format;
  if (input_format == "auto") {
    if (!request.batch_files.empty()) return argument_error_result("Batch input requires a resolved input format.");
    std::string error;
    const auto detected = detect_input_format(source, request.input_name, error);
    if (!detected) {
      auto result = argument_error_result(error);
      result.exit_code = 1;
      result.diagnostics.front().code = "DISA_FORMAT_DETECTION_FAILED";
      result.diagnostics.front().category = "parser";
      return result;
    }
    input_format = *detected;
  }

  std::string output_format = request.output_format;
  if (output_format == "auto") {
    const auto resolved = auto_output_format_for_input(input_format);
    if (!resolved) return argument_error_result("Cannot resolve output format for " + input_format);
    output_format = std::string(*resolved);
  }
  if (!is_allowed_conversion_route(input_format, output_format)) {
    return argument_error_result("Input format " + input_format + " cannot produce " + output_format + '.');
  }
  return input_format == "disa-xml-dsym" ? convert_symbol(request, source, input_format, output_format)
                                          : convert_footprint(request, source, input_format, output_format);
}

}  // namespace disa_converter
