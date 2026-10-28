#pragma once

#include "disa_converter/core_contract.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

inline constexpr std::size_t kDefaultConversionMaxBytes = 32U * 1024U * 1024U;
inline constexpr std::size_t kDefaultCurveSegments = 4096U;
inline constexpr std::size_t kMaxCurveSegments = 1048576U;

struct ConversionRequest {
  std::string input_name;
  std::string input_format = "auto";
  std::string output_format = "auto";
  std::vector<BatchFile> batch_files;
  std::optional<std::string> input_directory_name;
  std::size_t source_bytes = 0;
  std::size_t max_bytes = kDefaultConversionMaxBytes;
  std::size_t max_curve_segments = kDefaultCurveSegments;
};

CliResult run_conversion(const ConversionRequest& request, std::string_view source);

}  // namespace disa_converter
