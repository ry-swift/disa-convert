#include "disa_converter/formats.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace disa_converter {
namespace {

constexpr std::array<FormatInfo, 4> kFormats{{
    {FormatId::DisaXmlDsym, FormatFamily::Symbol, "disa-xml-dsym", ".xml.dsym", true, false, true},
    {FormatId::DisaXmlDfoo, FormatFamily::Footprint, "disa-xml-dfoo", ".xml.dfoo", true, false, true},
    {FormatId::GschSymbolLib, FormatFamily::Symbol, "gsch-symbol-lib", ".gsym", false, true, false},
    {FormatId::GftpFootprint, FormatFamily::Footprint, "gftp-footprint", ".gftp", false, true, false},
}};

bool ends_with_ci(std::string_view value, std::string_view suffix) {
  return value.size() >= suffix.size() &&
         std::equal(suffix.rbegin(), suffix.rend(), value.rbegin(), [](char left, char right) {
           return std::tolower(static_cast<unsigned char>(left)) == std::tolower(static_cast<unsigned char>(right));
         });
}

std::string file_name_only(std::string name) {
  const auto separator = name.find_last_of("/\\");
  if (separator != std::string::npos) name.erase(0, separator + 1U);
  return name;
}

std::string strip_suffix(std::string name, std::string_view suffix) {
  if (ends_with_ci(name, suffix)) name.resize(name.size() - suffix.size());
  return name.empty() ? "output" : name;
}

}  // namespace

std::span<const FormatInfo> all_format_infos() { return {kFormats.data(), kFormats.size()}; }

const FormatInfo* find_format(std::string_view name) {
  for (const auto& format : kFormats) {
    if (format.name == name) return &format;
  }
  return nullptr;
}

const FormatInfo* find_format(FormatId id) {
  for (const auto& format : kFormats) {
    if (format.id == id) return &format;
  }
  return nullptr;
}

std::optional<std::string_view> auto_output_format_for_input(std::string_view input_format) {
  if (input_format == "disa-xml-dsym") return "gsch-symbol-lib";
  if (input_format == "disa-xml-dfoo") return "gftp-footprint";
  return std::nullopt;
}

std::optional<std::string> detect_input_format(std::string_view source, std::string_view input_name,
                                               std::string& error) {
  const auto first = source.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    error = "Input is empty.";
    return std::nullopt;
  }
  if (source[first] == '{') {
    error = std::string(kJsonDisaRetiredMessage);
    return std::nullopt;
  }
  if (ends_with_ci(input_name, ".dsym")) return "disa-xml-dsym";
  if (ends_with_ci(input_name, ".dfoo")) return "disa-xml-dfoo";
  if (ends_with_ci(input_name, ".gsym") || ends_with_ci(input_name, ".gftp") || source[first] == '(') {
    error = "GSYM/GFTP input is not supported.";
    return std::nullopt;
  }
  if (source[first] == '<') {
    error = "XML input requires an explicit --input-format or a .dsym/.dfoo suffix.";
    return std::nullopt;
  }
  error = "Input must be DISA XML.";
  return std::nullopt;
}

std::string default_artifact_base(std::string input_name, std::string_view input_format) {
  auto name = file_name_only(std::move(input_name));
  if (input_format == "disa-xml-dsym") return strip_suffix(strip_suffix(std::move(name), ".xml.dsym"), ".dsym");
  if (input_format == "disa-xml-dfoo") return strip_suffix(strip_suffix(std::move(name), ".xml.dfoo"), ".dfoo");
  return name.empty() ? "output" : name;
}

bool is_allowed_conversion_route(std::string_view input, std::string_view output) {
  return (input == "disa-xml-dsym" && output == "gsch-symbol-lib") ||
         (input == "disa-xml-dfoo" && output == "gftp-footprint");
}

bool is_supported_input_format(std::string_view name) {
  if (name == "auto") return true;
  const auto* format = find_format(name);
  return format != nullptr && format->can_read;
}

bool is_retired_json_input_format(std::string_view name) {
  return name == "disa-json-dsym" || name == "disa-json-dfoo";
}

bool is_supported_output_format(std::string_view name) {
  if (name == "auto") return true;
  const auto* format = find_format(name);
  return format != nullptr && format->can_write;
}

}  // namespace disa_converter
