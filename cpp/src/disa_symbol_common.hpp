#pragma once

#include "disa_converter/disa.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace disa_converter::detail {

inline constexpr std::size_t kMaxDisaSymbolPackageBytes = 5U * 1024U * 1024U;
inline constexpr double kDisaPi = 3.14159265358979323846;

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path = {});
std::string lower_ascii(std::string value);
std::string project_disa_pin_name(std::string_view name, std::vector<DisaDiagnostic>* diagnostics = nullptr,
                                  std::string path = {});
std::string disa_attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                                 const std::optional<std::string>& reference, DisaSymbolPackage& package,
                                 std::string path);

}  // namespace disa_converter::detail
