#include "disa_converter/converter.hpp"

#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/formats.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <nlohmann/json.hpp>
#include <pugixml.hpp>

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

std::string trim_left(std::string_view source) {
  std::size_t index = 0;
  while (index < source.size() && std::isspace(static_cast<unsigned char>(source[index]))) ++index;
  return std::string(source.substr(index));
}

std::optional<std::string> detect_input_format(std::string_view source, std::string& error) {
  const std::string trimmed = trim_left(source);
  if (trimmed.empty()) {
    error = "Input is empty.";
    return std::nullopt;
  }
  if (trimmed.front() == '{') {
    try {
      const auto root = nlohmann::json::parse(trimmed, nullptr, true, true);
      if (!root.is_object()) {
        error = "DISA JSON root must be an object.";
        return std::nullopt;
      }
      const bool has_symbols = root.contains("Symbol") && root["Symbol"].is_array();
      const bool has_footprints = root.contains("Footprint") && root["Footprint"].is_array();
      if (has_symbols == has_footprints) {
        error = has_symbols ? "DISA JSON cannot contain both Symbol and Footprint arrays."
                            : "DISA JSON must contain a Symbol or Footprint array.";
        return std::nullopt;
      }
      return has_symbols ? std::optional<std::string>("disa-json-dsym")
                         : std::optional<std::string>("disa-json-dfoo");
    } catch (const nlohmann::json::exception& exception) {
      error = std::string("DISA JSON parse failed: ") + exception.what();
      return std::nullopt;
    }
  }
  if (trimmed.front() == '<') {
    pugi::xml_document document;
    const auto parsed = document.load_buffer(trimmed.data(), trimmed.size(), pugi::parse_default);
    if (!parsed) {
      error = std::string("DISA XML parse failed: ") + parsed.description();
      return std::nullopt;
    }
    const auto root = document.child("root");
    const bool has_symbols = root && root.child("Symbol");
    const bool has_footprints = root && root.child("Footprint");
    if (has_symbols == has_footprints) {
      error = has_symbols ? "DISA XML cannot contain both Symbol and Footprint nodes."
                          : "DISA XML must contain a Symbol or Footprint node.";
      return std::nullopt;
    }
    return has_symbols ? std::optional<std::string>("disa-xml-dsym")
                       : std::optional<std::string>("disa-xml-dfoo");
  }
  error = "Input must be DISA JSON or XML.";
  return std::nullopt;
}

std::string file_name_only(std::string name) {
  const auto separator = name.find_last_of("/\\");
  if (separator != std::string::npos) name.erase(0, separator + 1U);
  return name;
}

std::string strip_suffix(std::string name, std::string_view suffix) {
  if (name.size() >= suffix.size() && std::string_view(name).substr(name.size() - suffix.size()) == suffix) {
    name.resize(name.size() - suffix.size());
  }
  return name.empty() ? "output" : name;
}

std::string artifact_base(std::string input_name, std::string_view format) {
  std::string name = file_name_only(std::move(input_name));
  const auto* info = find_format(format);
  return info == nullptr ? (name.empty() ? "output" : name) : strip_suffix(std::move(name), info->extension);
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
    const auto package = input_format == "disa-json-dsym" ? parse_disa_symbol_package_json(content)
                                                          : parse_disa_symbol_package_xml(content);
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
                               ? artifact_base(request.input_name, input_format)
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

  auto convert_one = [&](std::string_view content, std::string_view file_name) {
    const auto package = input_format == "disa-json-dfoo" ? parse_disa_footprint_package_json(content)
                                                          : parse_disa_footprint_package_xml(content);
    for (const auto& diagnostic : package.diagnostics) {
      auto converted = diagnostic_from(diagnostic);
      if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    if (has_blocking_footprint_diagnostic(package)) return;
    fill_footprint_metrics(result.metrics, package.ir);
    const auto exported = export_gftp(package.ir);
    for (const auto& diagnostic : exported.diagnostics) {
      auto converted = diagnostic_from(diagnostic, "export");
      if (!file_name.empty()) converted.message = std::string(file_name) + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    if (!exported.ok) return;
    const std::string base = artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    result.artifacts.push_back({base + ".gftp", std::string(output_format), "footprint", exported.content});
  };

  if (request.batch_files.empty()) convert_one(source, {});
  else for (const auto& file : request.batch_files) convert_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics)) {
    result.artifacts.clear();
    return result;
  }
  if (result.artifacts.empty()) {
    result.diagnostics.push_back({"blocking", "EMPTY_FOOTPRINT_PACKAGE", "DISA input contains no footprints.", "parser"});
    return result;
  }
  result.ok = true;
  result.exit_code = 0;
  return result;
}

}  // namespace

CliResult run_conversion(const ConversionRequest& request, std::string_view source) {
  constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
  if (request.batch_files.empty() && source.size() > kMaxDisaBytes) {
    auto result = argument_error_result("DISA input exceeds the 5 MiB parser limit.");
    result.exit_code = 1;
    result.metrics.source_bytes = source.size();
    result.diagnostics.front().code = "DISA_INPUT_TOO_LARGE";
    result.diagnostics.front().category = "parser";
    return result;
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
    const auto detected = detect_input_format(source, error);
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
  const auto* input = find_format(input_format);
  const auto* output = find_format(output_format);
  if (input == nullptr || output == nullptr || input->family != output->family) {
    return argument_error_result("Input format " + input_format + " cannot produce " + output_format + '.');
  }
  return input->family == FormatFamily::Symbol
             ? convert_symbol(request, source, input_format, output_format)
             : convert_footprint(request, source, input_format, output_format);
}

}  // namespace disa_converter
