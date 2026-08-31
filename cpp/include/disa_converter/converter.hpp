#pragma once

#include "disa_converter/core_contract.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

struct ConversionRequest {
  std::string input_name;
  std::string input_format = "auto";
  std::string output_format = "auto";
  std::vector<BatchFile> batch_files;
  std::optional<std::string> input_directory_name;
  std::size_t source_bytes = 0;
  bool require_native = false;
};

CliResult run_conversion(const ConversionRequest& request, std::string_view source);

}  // namespace disa_converter
