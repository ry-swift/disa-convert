#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/footprint.hpp"
#include "kicad_interop/schematic.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <exception>
#include <optional>
#include <sstream>
#include <utility>

#ifndef KICAD_INTEROP_CPP_VERSION
#define KICAD_INTEROP_CPP_VERSION "0.0.0"
#endif

#ifndef KICAD_INTEROP_CPP_OS
#error "KICAD_INTEROP_CPP_OS must be defined by CMake"
#endif

#ifndef KICAD_INTEROP_CPP_ARCH
#error "KICAD_INTEROP_CPP_ARCH must be defined by CMake"
#endif

namespace kicad_interop {
namespace {

using Json = nlohmann::json;

// core_contract 聚合各格式命令结果，并输出 PC 团队依赖的 stdout JSON。这里保持手写序列化，是为了
// 固定字段顺序、减少 CLI 运行期依赖面，并避免把 nlohmann/json 扩散成所有核心路径的隐式前提。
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

Diagnostic parse_error(const FootprintDiagnostic& diagnostic) {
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

void fill_footprint_metrics(InspectResult& result, const FootprintPackageIR& ir) {
  result.metrics.footprint_count = ir.footprints.size();
  result.metrics.footprint_pad_count = 0;
  result.metrics.footprint_graphic_count = 0;
  for (const auto& footprint : ir.footprints) {
    result.metrics.footprint_pad_count += footprint.pads.size();
    result.metrics.footprint_graphic_count += footprint.lines.size() + footprint.attributes.size();
  }
}

bool looks_like_dfoo_xml(std::string_view source) {
  return source.find("<Footprint") != std::string_view::npos && source.find("<PadStack") != std::string_view::npos;
}

std::string strip_json_comments(std::string_view source, bool& ok) {
  std::string out;
  bool in_string = false;
  bool escaped = false;
  ok = true;
  for (std::size_t index = 0; index < source.size(); ++index) {
    const char ch = source[index];
    const char next = index + 1U < source.size() ? source[index + 1U] : '\0';
    if (in_string) {
      out.push_back(ch);
      if (escaped) {
        escaped = false;
      } else if (ch == '\\') {
        escaped = true;
      } else if (ch == '"') {
        in_string = false;
      }
      continue;
    }
    if (ch == '"') {
      in_string = true;
      out.push_back(ch);
    } else if (ch == '/' && next == '/') {
      while (index + 1U < source.size() && source[index + 1U] != '\n') ++index;
    } else if (ch == '/' && next == '*') {
      const auto end = source.find("*/", index + 2U);
      if (end == std::string_view::npos) {
        ok = false;
        return out;
      }
      index = end + 1U;
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

bool has_top_level_array(const Json& root, std::string_view key) {
  if (!root.is_object()) return false;
  const auto found = root.find(std::string(key));
  return found != root.end() && found->is_array();
}

struct JsonFormatDetection {
  std::string format_id = "disa-json-dsym";
  std::optional<Diagnostic> diagnostic;
};

JsonFormatDetection detect_json_format(std::string_view source) {
  bool comments_ok = true;
  const auto stripped = strip_json_comments(source, comments_ok);
  if (!comments_ok) {
    return {.diagnostic = blocking("INVALID_JSON", "DISA JSON contains unterminated block comment.", "parser")};
  }

  Json root;
  try {
    root = Json::parse(stripped);
  } catch (const std::exception& error) {
    return {.diagnostic = blocking("INVALID_JSON", std::string("DISA JSON parse failed: ") + error.what(), "parser")};
  }
  if (!root.is_object()) {
    return {.diagnostic = blocking("INVALID_JSON", "DISA JSON root must be an object.", "parser")};
  }

  const bool has_symbol = has_top_level_array(root, "Symbol");
  const bool has_footprint = has_top_level_array(root, "Footprint");
  if (has_symbol && has_footprint) {
    return {.diagnostic = blocking("CPP_AMBIGUOUS_JSON_FORMAT",
                                   "DISA JSON contains both Symbol and Footprint arrays; pass a single document kind.",
                                   "parser")};
  }
  if (has_footprint) return {.format_id = "disa-json-dfoo"};
  return {};
}

}  // namespace

InspectResult inspect_source(std::string_view source, std::string_view file_name) {
  (void)file_name;
  InspectResult result;
  bool semantic_parsed = false;
  result.metrics.source_bytes = source.size();

  // auto-detect 只参考第一个有效字符和格式自身根节点；文件名可以用于日志，但不能参与格式判定。
  // PC 集成会传入 stdin 和无扩展名 GSch fixture，后缀在这些场景中没有语义价值。
  const std::string trimmed = trim_left(source);
  if (starts_with(trimmed, "(")) {
    try {
      const auto document = parse_s_expr_document(source);
      const auto root = detect_document_root(document);
      if (root) {
        if (root->kind == "symbol-library") {
          // symbol-library inspect 必须真正进入领域 IR 后再填 metrics；只识别外壳会让 PC 侧误以为
          // 符号数量、诊断和后续转换能力都已经可用。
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
        } else if (root->kind == "footprint") {
          const auto footprint = parse_kicad_footprint(document);
          fill_footprint_metrics(result, footprint.ir);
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
    const auto detected_json = detect_json_format(trimmed);
    if (detected_json.diagnostic) {
      result.diagnostics.push_back(*detected_json.diagnostic);
    } else if (detected_json.format_id == "disa-json-dfoo") {
      const auto package = parse_disa_footprint_package_json(source);
      result.format_id = "disa-json-dfoo";
      result.kind = "footprint";
      fill_footprint_metrics(result, package.ir);
      semantic_parsed = !has_blocking_footprint_diagnostic(package);
      for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
      result.ok = semantic_parsed;
      result.exit_code = result.ok ? 0 : 1;
    } else {
      const auto package = parse_disa_symbol_package_json(source);
      const auto ir = to_symbol_library_ir(package);
      result.format_id = "disa-json-dsym";
      result.kind = "symbol-library";
      result.metrics.symbol_definition_count = ir.symbols.size();
      semantic_parsed = !has_blocking_disa_diagnostic(package);
      for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
      result.ok = semantic_parsed;
      result.exit_code = result.ok ? 0 : 1;
    }
  } else if (starts_with(trimmed, "<")) {
    if (looks_like_dfoo_xml(trimmed)) {
      const auto package = parse_disa_footprint_package_xml(source);
      result.format_id = "disa-xml-dfoo";
      result.kind = "footprint";
      fill_footprint_metrics(result, package.ir);
      semantic_parsed = !has_blocking_footprint_diagnostic(package);
      for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
      result.ok = semantic_parsed;
      result.exit_code = result.ok ? 0 : 1;
    } else {
      const auto package = parse_disa_symbol_package_xml(source);
      const auto ir = to_symbol_library_ir(package);
      result.format_id = "disa-xml-dsym";
      result.kind = "symbol-library";
      result.metrics.symbol_definition_count = ir.symbols.size();
      semantic_parsed = !has_blocking_disa_diagnostic(package);
      for (const auto& diagnostic : package.diagnostics) result.diagnostics.push_back(parse_error(diagnostic));
      result.ok = semantic_parsed;
      result.exit_code = result.ok ? 0 : 1;
    }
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

  // diagnosticCount/blockingDiagnosticCount 在序列化前按最终 diagnostics 重新计算；后续 command 层
  // 可能追加诊断，不能把 inspect 阶段的旧计数原样暴露给调用方。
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
  out << ",\"footprintCount\":" << result.metrics.footprint_count;
  out << ",\"footprintPadCount\":" << result.metrics.footprint_pad_count;
  out << ",\"footprintGraphicCount\":" << result.metrics.footprint_graphic_count;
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
                         KICAD_INTEROP_CPP_VERSION + "\",\"target\":\"native-cpp\",\"os\":\"" +
                         KICAD_INTEROP_CPP_OS + "\",\"arch\":\"" + KICAD_INTEROP_CPP_ARCH + "\"}";
  return result;
}

}  // namespace kicad_interop
