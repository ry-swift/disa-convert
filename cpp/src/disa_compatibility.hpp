#pragma once
#include "disa_xml_document.hpp"
#include <unordered_set>

namespace disa_converter::detail {
std::unordered_set<std::size_t> footprint_circle_curve_wrappers(
    const DisaXmlDocument& doc, ArrayView<std::string> names = {});
bool legacy_footprint_color_field(bool footprint, std::string_view owner, std::string_view field);
bool opaque_black_rgba(std::string_view value);
bool hidden_zero_size_text(const DisaXmlDocument& doc, std::size_t node,
                           ArrayView<std::string> names = {});
bool inactive_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                ArrayView<std::string> names = {});
double compatible_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                    std::string_view field, ArrayView<std::string> names = {});
}
