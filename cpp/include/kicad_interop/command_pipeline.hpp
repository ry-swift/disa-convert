#pragma once

#include "kicad_interop/core_contract.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop {

// CommandPipeline 是进程级命令的模板方法骨架：CLI 层负责参数、IO 和文件写出，pipeline 负责
// inspect/validate/import/export/convert 的通用控制流，再把真正的 parse/export 交给领域 adapter。
// 这个结构让新增格式优先扩展 registry 与 adapter，而不是继续在 main.cpp 追加 kind 分支。
struct CommandPipelineRequest {
  std::string command = "convert";
  std::string input;
  std::string input_format = "auto";
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  std::optional<std::string> compare_source;
  std::function<std::optional<std::string>()> compare_source_loader;
  std::string compare_source_name;
  std::vector<SymbolCommandBatchFile> batch_files;
  std::optional<std::string> input_directory_name;
  std::size_t source_bytes = 0;
  int space = 2;
};

CliResult run_command_pipeline(const CommandPipelineRequest& request, std::string_view source);

}  // namespace kicad_interop
