#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace disa_converter_cli {

inline std::filesystem::path path_from_utf8(std::string_view value) {
  return std::filesystem::u8path(value.begin(), value.end());
}

inline std::string path_to_utf8(const std::filesystem::path& path) {
  return path.u8string();
}

}  // namespace disa_converter_cli
