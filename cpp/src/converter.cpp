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

constexpr std::string_view kControlPrefix = "__disa_converter_";
constexpr std::string_view kPartialWarning =
    "Native target projection is incomplete; inspect diagnostics";

std::string escaped_source_key(std::string key) {
  return key.starts_with(kControlPrefix) ? "source:" + key : key;
}

void add_partial_warning(std::vector<Diagnostic>& diagnostics, std::string_view file_name, std::size_t start) {
  const auto first = diagnostics.begin() + static_cast<std::ptrdiff_t>(std::min(start, diagnostics.size()));
  if (std::any_of(first, diagnostics.end(),
                  [](const auto& item) { return item.code == "PARTIAL_NATIVE_PROJECTION"; })) return;
  std::string message = std::string(kPartialWarning);
  if (!file_name.empty()) message = std::string(file_name) + ": " + message;
  diagnostics.push_back({"warning", "PARTIAL_NATIVE_PROJECTION", std::move(message), "projector"});
}

void escape_symbol_source_properties(SymbolIR& symbol) {
  for (auto& property : symbol.properties) property.key = escaped_source_key(std::move(property.key));
}

void add_symbol_controls(SymbolIR& symbol, bool native_complete) {
  if (!native_complete) {
    symbol.properties.push_back({.id = symbol.id + "/control:status", .key = "__disa_converter_status",
                                 .value = "partial", .hidden = true});
    symbol.properties.push_back({.id = symbol.id + "/control:warning", .key = "__disa_converter_warning",
                                 .value = std::string(kPartialWarning), .hidden = true});
  }
}

SymbolIR placeholder_symbol(std::string name) {
  SymbolIR symbol{.id = "disa:symbol:partial:" + name, .name = std::move(name)};
  symbol.units.push_back({.id = symbol.id + "/unit:0", .name = symbol.name + "_0_1"});
  return symbol;
}

void escape_footprint_source_properties(FootprintIR& footprint) {
  for (auto& property : footprint.properties) property.key = escaped_source_key(std::move(property.key));
  for (auto& attribute : footprint.attributes) {
    attribute.key = escaped_source_key(std::move(attribute.key));
    attribute.text.kind = escaped_source_key(std::move(attribute.text.kind));
  }
}

void add_footprint_controls(FootprintIR& footprint, bool native_complete) {
  escape_footprint_source_properties(footprint);
  if (!native_complete) {
    footprint.properties.push_back({"__disa_converter_status", "partial"});
    footprint.properties.push_back({"__disa_converter_warning", std::string(kPartialWarning)});
  }
}

FootprintIR placeholder_footprint(std::string name) {
  return {.id = "disa:footprint:partial:" + name, .name = name, .value = name, .reference = "REF**"};
}

void fill_footprint_metrics(ConversionMetrics& metrics, const FootprintPackageIR& package) {
  metrics.footprint_count += package.footprints.size();
  for (const auto& footprint : package.footprints) {
    metrics.pad_count += footprint.pads.size();
    metrics.graphic_count += footprint.lines.size() + footprint.attributes.size();
  }
}

bool native_requirement_met(const ConversionRequest& request, CliResult& result) {
  if (!request.require_native || result.metrics.native_complete) return true;
  bool found = false;
  for (auto& diagnostic : result.diagnostics) {
    if (diagnostic.code != "PARTIAL_NATIVE_PROJECTION") continue;
    diagnostic.severity = "blocking";
    found = true;
  }
  if (!found) result.diagnostics.push_back(
      {"blocking", "PARTIAL_NATIVE_PROJECTION", std::string(kPartialWarning), "projector"});
  result.exit_code = 1;
  result.artifacts.clear();
  return false;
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
    bool native_complete = package.native_complete;
    const auto base = default_artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    if (parsed.symbols.empty()) {
      parsed.symbols.push_back(placeholder_symbol(base));
      native_complete = false;
    }
    result.metrics.native_complete = result.metrics.native_complete && native_complete;
    for (auto& symbol : parsed.symbols) escape_symbol_source_properties(symbol);
    add_symbol_controls(parsed.symbols.front(), native_complete);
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
  if (!native_requirement_met(request, result)) return result;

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
    const auto diagnostic_start = result.diagnostics.size();
    const auto package = parse_disa_footprint_package_xml(content);
    for (const auto& diagnostic : package.diagnostics) {
      auto converted = diagnostic_from(diagnostic);
      if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    if (has_blocking_footprint_diagnostic(package)) return;
    const std::string base = default_artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    auto projected = package.ir;
    bool native_complete = package.native_complete;
    if (projected.footprints.size() != 1U) {
      projected.footprints = {placeholder_footprint(base)};
      native_complete = false;
    }
    add_footprint_controls(projected.footprints.front(), native_complete);
    auto exported = export_gftp(projected);
    if (!exported.ok) {
      native_complete = false;
      for (const auto& diagnostic : exported.diagnostics) {
        auto converted = diagnostic_from(diagnostic, "export");
        converted.severity = "warning";
        if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
        result.diagnostics.push_back(std::move(converted));
      }
      projected.footprints = {placeholder_footprint(base)};
      add_footprint_controls(projected.footprints.front(), false);
      exported = export_gftp(projected);
    }
    result.metrics.native_complete = result.metrics.native_complete && native_complete;
    if (!native_complete) add_partial_warning(result.diagnostics, file_name, diagnostic_start);
    if (!exported.ok) {
      for (const auto& diagnostic : exported.diagnostics)
        result.diagnostics.push_back(diagnostic_from(diagnostic, "export"));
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
  if (!native_requirement_met(request, result)) return result;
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
