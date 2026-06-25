#pragma once

#include "kicad_interop/disa.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

namespace kicad_interop::detail {

inline constexpr std::size_t kMaxDisaSymbolPackageBytes = 5U * 1024U * 1024U;
inline constexpr double kDisaPi = 3.14159265358979323846;

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path = {});
std::string disa_electrical_type(std::string_view kicad);
std::string disa_pin_shape(std::string_view kicad_graphic_style);
std::string lower_ascii(std::string value);
std::string disa_fill_style(const std::optional<FillStyle>& fill);
bool disa_fill_visible(const std::optional<FillStyle>& fill);
bool disa_line_visible(const std::optional<StrokeStyle>& stroke);
double disa_line_width(const std::optional<StrokeStyle>& stroke);
std::string disa_attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                                 const std::optional<std::string>& reference, DisaSymbolPackage& package,
                                 std::string path);
std::string apply_trailing_newline_policy(std::string text, bool trailing_newline);

}  // namespace kicad_interop::detail
