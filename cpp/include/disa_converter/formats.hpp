#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace disa_converter {

enum class FormatFamily { Symbol, Footprint };

enum class FormatId {
  DisaXmlDsym,
  DisaXmlDfoo,
  GschSymbolLib,
  GftpFootprint,
};

inline constexpr std::string_view kJsonDisaRetiredMessage = "JSON DISA input is no longer supported.";

struct FormatInfo {
  FormatId id;
  FormatFamily family;
  std::string_view name;
  std::string_view extension;
  bool can_read = false;
  bool can_write = false;
  bool supports_directory = false;
};

std::span<const FormatInfo> all_format_infos();
const FormatInfo* find_format(std::string_view name);
const FormatInfo* find_format(FormatId id);
std::optional<std::string_view> auto_output_format_for_input(std::string_view input_format);
std::optional<std::string> detect_input_format(std::string_view source, std::string_view input_name,
                                               std::string& error);
std::string default_artifact_base(std::string input_name, std::string_view input_format);
bool is_allowed_conversion_route(std::string_view input_format, std::string_view output_format);
bool is_native_format(std::string_view format);
bool is_supported_input_format(std::string_view name);
bool is_retired_json_input_format(std::string_view name);
bool is_supported_output_format(std::string_view name);

}  // namespace disa_converter
