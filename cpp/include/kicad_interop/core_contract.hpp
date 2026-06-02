#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

struct Diagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string category;
};

struct InspectMetrics {
  std::string kind;
  std::size_t source_bytes = 0;
  std::size_t symbol_definition_count = 0;
  std::size_t schematic_symbol_instance_count = 0;
  std::size_t connection_node_count = 0;
  std::size_t diagnostic_count = 0;
  std::size_t blocking_diagnostic_count = 0;
};

struct Artifact {
  std::string filename;
  std::string format_id;
  std::string kind;
  std::string content;
};

struct SymbolCommandBatchFile {
  std::string file_name;
  std::string source;
};

struct CliResult {
  std::string schema_version = "1.0";
  std::string command = "inspect";
  bool ok = false;
  int exit_code = 1;
  std::string format_id;
  std::string kind;
  InspectMetrics metrics;
  std::vector<Diagnostic> diagnostics;
  std::string document_json;
  std::vector<Artifact> artifacts;
  // C++ 字段使用 snake_case；stdout JSON 仍按 PC 合同序列化为 outputFiles。
  std::vector<std::string> output_files;
};

using InspectResult = CliResult;

struct SymbolCommandRequest {
  std::string command = "convert";
  std::string input;
  std::string input_format = "auto";
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  std::optional<std::string> compare_source;
  std::string compare_source_name;
  std::vector<SymbolCommandBatchFile> batch_files;
  std::optional<std::string> input_directory_name;
  std::size_t source_bytes = 0;
  int space = 2;
};

struct SchematicCommandRequest {
  std::string command = "convert";
  std::string input;
  std::string input_format = "auto";
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  bool compare_source_requested = false;
  std::string compare_source_name;
  std::size_t source_bytes = 0;
  int space = 2;
};

// 这是 v3.0 Phase 26 的边界合同：固定 PC stdout JSON 形状，但不假装完成后续语义解析。
InspectResult inspect_source(std::string_view source, std::string_view file_name = {});
std::string result_to_json(const InspectResult& result);
std::string inspect_source_json(std::string_view source, std::string_view file_name = {});

CliResult argument_error_result(std::string_view command, std::string_view message);
CliResult io_error_result(std::string_view command, std::string_view message);
CliResult unavailable_command_result(std::string_view command);
CliResult help_result(std::string_view command);
CliResult version_result();
CliResult run_symbol_command(const SymbolCommandRequest& request, std::string_view source);
CliResult run_schematic_command(const SchematicCommandRequest& request, std::string_view source);

// C ABI/WASM 入口共用 JSON 字符串，避免把 C++ STL ABI 暴露给外部宿主。
std::string process_json_request(std::string_view request_json);
std::string unavailable_command_json(std::string_view command);

}  // namespace kicad_interop
