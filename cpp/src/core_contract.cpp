#include "kicad_interop/core_contract.hpp"

#include <algorithm>
#include <sstream>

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
          out << "\\u00";
          constexpr char hex[] = "0123456789abcdef";
          out << hex[(byte >> 4) & 0x0f] << hex[byte & 0x0f];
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

Diagnostic baseline_warning() {
  return {
    "warning",
    "CPP_CORE_BASELINE_ONLY",
    "C++ core baseline only detects the document envelope; semantic parsing is gated by later v3.0 phases.",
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

}  // namespace

InspectResult inspect_source(std::string_view source, std::string_view file_name) {
  (void)file_name;
  InspectResult result;
  result.metrics.source_bytes = source.size();

  const std::string trimmed = trim_left(source);
  if (starts_with(trimmed, "(kicad_symbol_lib")) {
    result.ok = true;
    result.exit_code = 0;
    result.format_id = "kicad-symbol-lib";
    result.kind = "symbol-library";
  } else if (starts_with(trimmed, "(gsch_symbol_lib")) {
    result.ok = true;
    result.exit_code = 0;
    result.format_id = "gsch-symbol-lib";
    result.kind = "symbol-library";
  } else if (starts_with(trimmed, "(kicad_sch")) {
    result.ok = true;
    result.exit_code = 0;
    result.format_id = "kicad-schematic";
    result.kind = "schematic";
  } else if (starts_with(trimmed, "{")) {
    result.ok = true;
    result.exit_code = 0;
    result.format_id = "disa-json-dsym";
    result.kind = "symbol-library";
  } else if (starts_with(trimmed, "<")) {
    result.ok = true;
    result.exit_code = 0;
    result.format_id = "disa-xml-dsym";
    result.kind = "symbol-library";
  } else {
    result.diagnostics.push_back(unsupported_input());
  }

  if (result.ok) {
    result.metrics.kind = result.kind;
    result.diagnostics.push_back(baseline_warning());
  }

  result.metrics.diagnostic_count = result.diagnostics.size();
  result.metrics.blocking_diagnostic_count = static_cast<std::size_t>(
    std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const Diagnostic& diagnostic) {
      return diagnostic.severity == "blocking";
    }));
  return result;
}

std::string result_to_json(const InspectResult& result) {
  std::ostringstream out;
  out << '{';
  append_json_string_field(out, "schemaVersion", "cpp-core-v0");
  out << ',';
  append_json_string_field(out, "command", result.command);
  out << ",\"ok\":" << (result.ok ? "true" : "false");
  out << ",\"exitCode\":" << result.exit_code;
  if (!result.format_id.empty()) {
    out << ',';
    append_json_string_field(out, "formatId", result.format_id);
  }
  if (!result.kind.empty()) {
    out << ',';
    append_json_string_field(out, "kind", result.kind);
  }
  out << ",\"metrics\":{";
  append_json_string_field(out, "kind", result.metrics.kind);
  out << ",\"sourceBytes\":" << result.metrics.source_bytes;
  out << ",\"symbolDefinitionCount\":" << result.metrics.symbol_definition_count;
  out << ",\"schematicSymbolInstanceCount\":" << result.metrics.schematic_symbol_instance_count;
  out << ",\"connectionNodeCount\":" << result.metrics.connection_node_count;
  out << ",\"diagnosticCount\":" << result.metrics.diagnostic_count;
  out << ",\"blockingDiagnosticCount\":" << result.metrics.blocking_diagnostic_count;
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
  out << "]}";
  return out.str();
}

std::string inspect_source_json(std::string_view source, std::string_view file_name) {
  return result_to_json(inspect_source(source, file_name));
}

std::string unavailable_command_json(std::string_view command) {
  InspectResult result;
  result.command = std::string(command);
  result.diagnostics.push_back({
    "blocking",
    "CPP_COMMAND_UNAVAILABLE",
    "This C++ command is reserved for later v3.0 implementation phases.",
    "environment"
  });
  result.metrics.diagnostic_count = 1;
  result.metrics.blocking_diagnostic_count = 1;
  return result_to_json(result);
}

std::string process_json_request(std::string_view request_json) {
  // Phase 24 只固定 JSON 字符串入口；真正 JSON 解析会在引入 nlohmann/json 后实现。
  if (request_json.find("\"command\":\"inspect\"") != std::string_view::npos) {
    return inspect_source_json(request_json, {});
  }
  return unavailable_command_json("json-request");
}

}  // namespace kicad_interop
