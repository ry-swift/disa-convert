#pragma once

#include <cstddef>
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

struct InspectResult {
  bool ok = false;
  std::string command = "inspect";
  int exit_code = 1;
  std::string format_id;
  std::string kind;
  InspectMetrics metrics;
  std::vector<Diagnostic> diagnostics;
};

// 这是 v3.0 Phase 24 的边界合同：先固定 DTO 形状，不在此阶段假装完成语义解析。
InspectResult inspect_source(std::string_view source, std::string_view file_name = {});
std::string result_to_json(const InspectResult& result);
std::string inspect_source_json(std::string_view source, std::string_view file_name = {});

// C ABI/WASM 入口共用 JSON 字符串，避免把 C++ STL ABI 暴露给外部宿主。
std::string process_json_request(std::string_view request_json);
std::string unavailable_command_json(std::string_view command);

}  // namespace kicad_interop

