#include "disa_converter/formats.hpp"

#include <array>

namespace disa_converter {
namespace {

constexpr std::array<FormatInfo, 6> kFormats{{
    {FormatId::DisaJsonDsym, FormatFamily::Symbol, "disa-json-dsym", ".json.dsym", true, false, true},
    {FormatId::DisaXmlDsym, FormatFamily::Symbol, "disa-xml-dsym", ".xml.dsym", true, false, true},
    {FormatId::DisaJsonDfoo, FormatFamily::Footprint, "disa-json-dfoo", ".json.dfoo", true, false, true},
    {FormatId::DisaXmlDfoo, FormatFamily::Footprint, "disa-xml-dfoo", ".xml.dfoo", true, false, true},
    {FormatId::GschSymbolLib, FormatFamily::Symbol, "gsch-symbol-lib", ".gsym", false, true, false},
    {FormatId::GftpFootprint, FormatFamily::Footprint, "gftp-footprint", ".gftp", false, true, false},
}};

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
  const auto* input = find_format(input_format);
  if (input == nullptr || !input->can_read) return std::nullopt;
  return input->family == FormatFamily::Symbol ? std::optional<std::string_view>("gsch-symbol-lib")
                                                : std::optional<std::string_view>("gftp-footprint");
}

bool is_supported_input_format(std::string_view name) {
  if (name == "auto") return true;
  const auto* format = find_format(name);
  return format != nullptr && format->can_read;
}

bool is_supported_output_format(std::string_view name) {
  if (name == "auto") return true;
  const auto* format = find_format(name);
  return format != nullptr && format->can_write;
}

}  // namespace disa_converter
