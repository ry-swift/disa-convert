#pragma once

#include "kicad_interop/core_contract.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace kicad_interop_cli {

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
