#pragma once

#include <string_view>

namespace disa_converter {

constexpr bool starts_with(std::string_view value, std::string_view prefix) noexcept {
  return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

constexpr bool ends_with(std::string_view value, std::string_view suffix) noexcept {
  return value.size() >= suffix.size() && value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

constexpr bool starts_with(std::string_view value, char prefix) noexcept {
  return !value.empty() && value.front() == prefix;
}

constexpr bool ends_with(std::string_view value, char suffix) noexcept {
  return !value.empty() && value.back() == suffix;
}

}  // namespace disa_converter
