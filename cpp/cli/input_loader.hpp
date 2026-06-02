#pragma once

#include "kicad_interop/core_contract.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace kicad_interop_cli {

// CLI 输入层集中处理路径类型、大小上限、stdin 和 DISA 目录批处理判定。核心库只接收已经受限的
// 文本或批量文件列表，使 stdout 合同、exit code 分类和文件系统安全边界都由同一个入口维护。
struct InputLoadOptions {
  std::string command = "inspect";
  std::string input = "-";
  std::string input_format = "auto";
  std::size_t max_bytes = 0;
};

struct LoadedInput {
  bool ok = false;
  bool argument_error = false;
  std::string content;
  std::string message;
  std::size_t source_bytes = 0;
  std::optional<std::string> batch_format;
  std::optional<std::string> directory_name;
  std::vector<kicad_interop::SymbolCommandBatchFile> batch_files;
};

LoadedInput load_input_bounded(const InputLoadOptions& options);

}  // namespace kicad_interop_cli
