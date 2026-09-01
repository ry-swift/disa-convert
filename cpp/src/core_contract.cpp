#include "disa_converter/core_contract.hpp"

#include <sstream>

#ifndef DISA_CONVERTER_CPP_VERSION
#define DISA_CONVERTER_CPP_VERSION "0.0.0"
#endif

#ifndef DISA_CONVERTER_CPP_OS
#error "DISA_CONVERTER_CPP_OS must be defined by CMake"
#endif

#ifndef DISA_CONVERTER_CPP_ARCH
#error "DISA_CONVERTER_CPP_ARCH must be defined by CMake"
#endif

namespace disa_converter {
namespace {

std::string json_escape(std::string_view value) {
  std::ostringstream out;
  for (const char ch : value) {
    switch (ch) {
      case '\\': out << "\\\\"; break;
      case '"': out << "\\\""; break;
      case '\n': out << "\\n"; break;
      case '\r': out << "\\r"; break;
      case '\t': out << "\\t"; break;
      default: out << ch; break;
    }
  }
  return out.str();
}

void string_field(std::ostringstream& out, std::string_view key, std::string_view value) {
  out << '"' << key << "\":\"" << json_escape(value) << '"';
}

std::size_t blocking_count(const std::vector<Diagnostic>& diagnostics) {
  std::size_t count = 0;
  for (const auto& diagnostic : diagnostics) {
    if (diagnostic.severity == "blocking") ++count;
  }
  return count;
}

CliResult error_result(int exit_code, std::string code, std::string message, std::string category) {
  CliResult result;
  result.exit_code = exit_code;
  result.diagnostics.push_back({"blocking", std::move(code), std::move(message), std::move(category)});
  return result;
}

}  // namespace

std::string result_to_json(const CliResult& result) {
  std::ostringstream out;
  out << '{';
  string_field(out, "schemaVersion", result.schema_version);
  out << ',';
  string_field(out, "command", result.command);
  out << ",\"ok\":" << (result.ok ? "true" : "false") << ",\"exitCode\":" << result.exit_code << ',';
  if (result.format_id.empty()) out << "\"formatId\":null";
  else string_field(out, "formatId", result.format_id);
  out << ',';
  if (result.kind.empty()) out << "\"kind\":null";
  else string_field(out, "kind", result.kind);
  out << ",\"metrics\":{\"sourceBytes\":" << result.metrics.source_bytes
      << ",\"symbolCount\":" << result.metrics.symbol_count
      << ",\"footprintCount\":" << result.metrics.footprint_count
      << ",\"padCount\":" << result.metrics.pad_count
      << ",\"graphicCount\":" << result.metrics.graphic_count
      << ",\"nativeComplete\":" << (result.metrics.native_complete ? "true" : "false")
      << ",\"diagnosticCount\":" << result.diagnostics.size()
      << ",\"blockingDiagnosticCount\":" << blocking_count(result.diagnostics) << '}';
  out << ",\"diagnostics\":[";
  for (std::size_t index = 0; index < result.diagnostics.size(); ++index) {
    if (index != 0) out << ',';
    const auto& diagnostic = result.diagnostics[index];
    out << '{';
    string_field(out, "severity", diagnostic.severity);
    out << ',';
    string_field(out, "code", diagnostic.code);
    out << ',';
    string_field(out, "message", diagnostic.message);
    out << ',';
    string_field(out, "category", diagnostic.category);
    out << '}';
  }
  out << "],\"artifacts\":[";
  for (std::size_t index = 0; index < result.artifacts.size(); ++index) {
    if (index != 0) out << ',';
    const auto& artifact = result.artifacts[index];
    out << '{';
    string_field(out, "filename", artifact.filename);
    out << ',';
    string_field(out, "formatId", artifact.format_id);
    out << ',';
    string_field(out, "kind", artifact.kind);
    out << ',';
    string_field(out, "content", artifact.content);
    out << '}';
  }
  out << "],\"outputFiles\":[";
  for (std::size_t index = 0; index < result.output_files.size(); ++index) {
    if (index != 0) out << ',';
    out << '"' << json_escape(result.output_files[index]) << '"';
  }
  out << "]}";
  return out.str();
}

CliResult argument_error_result(std::string_view message) {
  return error_result(2, "CLI_ARGUMENT_ERROR", std::string(message), "arguments");
}

CliResult io_error_result(std::string_view message) {
  return error_result(3, "CLI_IO_ERROR", std::string(message), "io");
}

CliResult help_result() {
  CliResult result;
  result.command = "help";
  result.ok = true;
  result.exit_code = 0;
  result.artifacts.push_back({"help.json", "help", "metadata",
                              "{\"usage\":\"disa-converter convert --input <path> --input-format <auto|disa-xml-dsym|disa-xml-dfoo> --format <auto|gsch-symbol-lib|gftp-footprint> [--require-native] --output <path>; Input formats: disa-xml-dsym, disa-xml-dfoo; Output formats: gsch-symbol-lib, gftp-footprint\"}"});
  return result;
}

CliResult version_result() {
  CliResult result;
  result.command = "version";
  result.ok = true;
  result.exit_code = 0;
  result.artifacts.push_back({"version.json", "version", "metadata",
                              std::string("{\"name\":\"disa-converter\",\"version\":\"") +
                                  DISA_CONVERTER_CPP_VERSION + "\",\"os\":\"" + DISA_CONVERTER_CPP_OS +
                                  "\",\"arch\":\"" + DISA_CONVERTER_CPP_ARCH + "\"}"});
  return result;
}

}  // namespace disa_converter
