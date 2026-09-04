#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace disa_converter_cli {

inline std::filesystem::path path_from_utf8(std::string_view value) {
  const std::u8string utf8(reinterpret_cast<const char8_t*>(value.data()), value.size());
  return std::filesystem::path(utf8);
}

inline std::string path_to_utf8(const std::filesystem::path& path) {
  const auto utf8 = path.u8string();
  return {reinterpret_cast<const char*>(utf8.data()), utf8.size()};
}

}  // namespace disa_converter_cli
