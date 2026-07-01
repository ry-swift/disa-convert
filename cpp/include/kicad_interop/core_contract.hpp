#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

// core_contract 定义 PC 团队直接消费的进程级 stdout JSON 合同，不再承诺 C ABI 或 SDK。内部 DTO
// 可以使用 C++ 命名风格，但 result_to_json 必须持续输出 schemaVersion、formatId、outputFiles
// 等既定 camelCase 字段。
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
  std::size_t footprint_count = 0;
  std::size_t footprint_pad_count = 0;
  std::size_t footprint_graphic_count = 0;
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
  // 内部字段保持 snake_case；序列化时仍按 PC 合同输出为 outputFiles，避免调用方因 C++ 命名变化
  // 看到 JSON 字段漂移。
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

// schematic 当前还没有完整 --compare-source 语义 diff。请求字段保留在合同中，但执行时返回明确
// 阻断诊断，避免调用方误以为原理图已经完成等价性校验。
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

// footprint 与 symbol/schematic 保持进程级命令边界一致，但不支持从其它 kind 推导封装。调用方必须
// 传入 `.kicad_mod`、DFOO JSON 或 DFOO XML，避免物理封装几何被从原理图符号中伪造出来。
struct FootprintCommandRequest {
  std::string command = "convert";
  std::string input;
  std::string input_format = "auto";
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  std::vector<SymbolCommandBatchFile> batch_files;
  std::optional<std::string> input_directory_name;
  std::size_t source_bytes = 0;
  int space = 2;
};

// inspect_source 是 CLI 进入核心库的稳定边界：负责固定 PC stdout JSON 形状和格式识别结果，
// 但具体语义深度由 symbol/schematic/DISA 各路线按当前阶段能力提供。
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
CliResult run_footprint_command(const FootprintCommandRequest& request, std::string_view source);

}  // namespace kicad_interop
