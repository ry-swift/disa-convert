#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/schematic.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>
#include <sstream>
#include <utility>

#ifndef KICAD_INTEROP_CPP_VERSION
#define KICAD_INTEROP_CPP_VERSION "0.0.0"
#endif

namespace kicad_interop {
namespace {

std::string trim_left(std::string_view value) {
  const auto first = std::find_if_not(value.begin(), value.end(), [](unsigned char ch) {
    return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t';
  });
  return std::string(first, value.end());
}

bool starts_with(std::string_view value, std::string_view prefix) {
  return value.size() >= prefix.size() && value.substr(0, prefix.size()) == prefix;
}

std::string json_escape(std::string_view value) {
  std::ostringstream out;
  for (const char ch : value) {
    const auto byte = static_cast<unsigned char>(ch);
    switch (ch) {
      case '\\':
        out << "\\\\";
        break;
      case '"':
        out << "\\\"";
        break;
      case '\n':
        out << "\\n";
        break;
      case '\r':
        out << "\\r";
        break;
      case '\t':
        out << "\\t";
        break;
      default:
        if (byte < 0x20) {
          constexpr char hex[] = "0123456789abcdef";
          out << "\\u00" << hex[(byte >> 4) & 0x0f] << hex[byte & 0x0f];
        } else {
          out << ch;
        }
        break;
    }
  }
  return out.str();
}

void append_json_string_field(std::ostringstream& out, std::string_view key, std::string_view value) {
  out << '"' << key << "\":\"" << json_escape(value) << '"';
}

void append_json_nullable_string_field(std::ostringstream& out, std::string_view key, std::string_view value) {
  out << '"' << key << "\":";
  if (value.empty()) {
    out << "null";
  } else {
    out << '"' << json_escape(value) << '"';
  }
}

Diagnostic baseline_warning() {
  return {
    "warning",
    "CPP_PHASE26_BASELINE_ONLY",
    "C++ CLI Phase 26 only detects the document envelope; semantic parsing is gated by later v3.0 phases.",
    "parser"
  };
}

Diagnostic unsupported_input() {
  return {
    "blocking",
    "CPP_UNSUPPORTED_FORMAT",
    "C++ core baseline could not detect a supported KiCad/DISA document root.",
    "parser"
  };
}

Diagnostic parse_error(const SExprParseError& error) {
  std::ostringstream message;
  message << error.message();
  if (error.position()) {
    message << " at " << error.position()->line << ':' << error.position()->column;
  }
  return {"blocking", "CPP_SEXPR_PARSE_ERROR", message.str(), "parser"};
}

Diagnostic parse_error(const DisaDiagnostic& diagnostic) {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) {
    message += " (" + diagnostic.path + ")";
  }
  return {diagnostic.severity, diagnostic.code, std::move(message), "parser"};
}

Diagnostic blocking(std::string code, std::string message, std::string category) {
  return {"blocking", std::move(code), std::move(message), std::move(category)};
}

std::size_t blocking_count(const std::vector<Diagnostic>& diagnostics) {
  return static_cast<std::size_t>(
    std::count_if(diagnostics.begin(), diagnostics.end(), [](const Diagnostic& diagnostic) {
      return diagnostic.severity == "blocking";
    }));
}

}  // namespace

InspectResult inspect_source(std::string_view source, std::string_view file_name) {
  (void)file_name;
  InspectResult result;
  bool semantic_parsed = false;
  result.metrics.source_bytes = source.size();

  const std::string trimmed = trim_left(source);
  if (starts_with(trimmed, "(")) {
    try {
      const auto document = parse_s_expr_document(source);
      const auto root = detect_document_root(document);
      if (root) {
        if (root->kind == "symbol-library") {
          // Phase 28 开始 symbol-library route 必须真的进入领域 IR；否则 PC 侧 metrics 会误导调用方。
          const auto library = parse_symbol_library(document);
          const auto ir = to_symbol_library_ir(library);
          result.metrics.symbol_definition_count = ir.symbols.size();
          semantic_parsed = true;
        } else if (root->kind == "schematic") {
          const auto schematic = parse_kicad_schematic(document);
          const auto ir = to_schematic_ir(schematic);
          result.metrics.schematic_symbol_instance_count = ir.symbols.size();
          result.metrics.connection_node_count = ir.wires.size() + ir.buses.size() + ir.bus_entries.size() +
                                                 ir.junctions.size() + ir.no_connects.size() + ir.labels.size() +
                                                 ir.global_labels.size() + ir.hierarchical_labels.size() +
                                                 ir.sheets.size();
          semantic_parsed = true;
        }
        result.ok = true;
        result.exit_code = 0;
        result.format_id = root->format_id;
        result.kind = root->kind;
      } else {
        result.diagnostics.push_back(unsupported_input());
      }
    } catch (const SExprParseError& error) {
      result.diagnostics.push_back(parse_error(error));
    }
  } else if (starts_with(trimmed, "{")) {
    const auto package = parse_disa_symbol_package_json(source);
    const auto ir = to_symbol_library_ir(package);
    result.format_id = "disa-json-dsym";
    result.kind = "symbol-library";
    result.metrics.symbol_definition_count = ir.symbols.size();
    semantic_parsed = !has_blocking_disa_diagnostic(package);
    for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
    result.ok = semantic_parsed;
    result.exit_code = result.ok ? 0 : 1;
  } else if (starts_with(trimmed, "<")) {
    const auto package = parse_disa_symbol_package_xml(source);
    const auto ir = to_symbol_library_ir(package);
    result.format_id = "disa-xml-dsym";
    result.kind = "symbol-library";
    result.metrics.symbol_definition_count = ir.symbols.size();
    semantic_parsed = !has_blocking_disa_diagnostic(package);
    for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
    result.ok = semantic_parsed;
    result.exit_code = result.ok ? 0 : 1;
  } else {
    result.diagnostics.push_back(unsupported_input());
  }

  if (result.ok) {
    result.metrics.kind = result.kind;
    if (!semantic_parsed) {
      result.diagnostics.push_back(baseline_warning());
    }
  }

  result.metrics.diagnostic_count = result.diagnostics.size();
  result.metrics.blocking_diagnostic_count = blocking_count(result.diagnostics);
  return result;
}

std::string result_to_json(const InspectResult& result) {
  std::ostringstream out;
  const std::size_t diagnostic_count = result.diagnostics.size();
  const std::size_t blocking_diagnostic_count = blocking_count(result.diagnostics);

  out << '{';
  append_json_string_field(out, "schemaVersion", result.schema_version.empty() ? "1.0" : result.schema_version);
  out << ',';
  append_json_string_field(out, "command", result.command);
  out << ",\"ok\":" << (result.ok ? "true" : "false");
  out << ",\"exitCode\":" << result.exit_code << ',';
  append_json_nullable_string_field(out, "formatId", result.format_id);
  out << ',';
  append_json_nullable_string_field(out, "kind", result.kind);
  out << ",\"metrics\":{";
  append_json_string_field(out, "kind", result.metrics.kind);
  out << ",\"sourceBytes\":" << result.metrics.source_bytes;
  out << ",\"symbolDefinitionCount\":" << result.metrics.symbol_definition_count;
  out << ",\"schematicSymbolInstanceCount\":" << result.metrics.schematic_symbol_instance_count;
  out << ",\"connectionNodeCount\":" << result.metrics.connection_node_count;
  out << ",\"diagnosticCount\":" << diagnostic_count;
  out << ",\"blockingDiagnosticCount\":" << blocking_diagnostic_count;
  out << "},\"diagnostics\":[";
  for (std::size_t index = 0; index < result.diagnostics.size(); ++index) {
    const Diagnostic& diagnostic = result.diagnostics[index];
    if (index != 0) {
      out << ',';
    }
    out << '{';
    append_json_string_field(out, "severity", diagnostic.severity);
    out << ',';
    append_json_string_field(out, "code", diagnostic.code);
    out << ',';
    append_json_string_field(out, "message", diagnostic.message);
    out << ',';
    append_json_string_field(out, "category", diagnostic.category);
    out << '}';
  }
  out << "],\"document\":";
  if (result.document_json.empty()) {
    out << "null";
  } else {
    out << result.document_json;
  }
  out << ",\"artifacts\":[";
  for (std::size_t index = 0; index < result.artifacts.size(); ++index) {
    const Artifact& artifact = result.artifacts[index];
    if (index != 0) {
      out << ',';
    }
    out << '{';
    append_json_string_field(out, "filename", artifact.filename);
    out << ',';
    append_json_string_field(out, "formatId", artifact.format_id);
    out << ',';
    append_json_string_field(out, "kind", artifact.kind);
    out << ',';
    append_json_string_field(out, "content", artifact.content);
    out << '}';
  }
  out << "],\"outputFiles\":[";
  for (std::size_t index = 0; index < result.output_files.size(); ++index) {
    if (index != 0) {
      out << ',';
    }
    out << '"' << json_escape(result.output_files[index]) << '"';
  }
  out << "]}";
  return out.str();
}

std::string inspect_source_json(std::string_view source, std::string_view file_name) {
  return result_to_json(inspect_source(source, file_name));
}

CliResult argument_error_result(std::string_view command, std::string_view message) {
  InspectResult result;
  result.command = command.empty() ? "unknown" : std::string(command);
  result.exit_code = 2;
  result.diagnostics.push_back(blocking("CLI_ARGUMENT_ERROR", std::string(message), "arguments"));
  return result;
}

CliResult io_error_result(std::string_view command, std::string_view message) {
  InspectResult result;
  result.command = command.empty() ? "unknown" : std::string(command);
  result.exit_code = 3;
  result.diagnostics.push_back(blocking("CLI_IO_ERROR", std::string(message), "io"));
  return result;
}

CliResult unavailable_command_result(std::string_view command) {
  InspectResult result;
  result.command = command.empty() ? "unknown" : std::string(command);
  result.diagnostics.push_back(blocking(
    "CPP_COMMAND_UNAVAILABLE",
    "This C++ command route is reserved for later v3.0 implementation phases.",
    "environment"));
  return result;
}

CliResult help_result(std::string_view command) {
  InspectResult result;
  result.command = command.empty() ? "help" : std::string(command);
  result.ok = true;
  result.exit_code = 0;
  result.document_json =
    "{\"usage\":\"kicad-symbol-toolkit <command> [options]\","
    "\"commands\":[\"inspect\",\"validate\",\"import\",\"export\",\"convert\"],"
    "\"options\":[\"--input/-i\",\"--output/-o\",\"--input-format\",\"--format/-f\","
    "\"--filename\",\"--max-bytes\",\"--space\",\"--compare-source\",\"--version\",\"--help\"]}";
  return result;
}

CliResult version_result() {
  InspectResult result;
  result.command = "version";
  result.ok = true;
  result.exit_code = 0;
  result.document_json = std::string("{\"name\":\"kicad-symbol-toolkit\",\"version\":\"") +
                         KICAD_INTEROP_CPP_VERSION + "\",\"target\":\"native-cpp\"}";
  return result;
}

std::string unavailable_command_json(std::string_view command) {
  return result_to_json(unavailable_command_result(command));
}

std::string process_json_request(std::string_view request_json) {
  // Phase 26 只固定 JSON 字符串入口；真正 JSON 解析会在引入 nlohmann/json 后实现。
  if (request_json.find("\"command\":\"inspect\"") != std::string_view::npos) {
    return inspect_source_json(request_json, {});
  }
  return unavailable_command_json("json-request");
}

}  // namespace kicad_interop
