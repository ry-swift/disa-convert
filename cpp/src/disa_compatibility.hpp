#pragma once
#include "disa_xml_document.hpp"

namespace disa_converter::detail {
bool hidden_zero_size_text(const DisaXmlDocument& doc, std::size_t node,
                           ArrayView<std::string> names = {});
bool inactive_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                ArrayView<std::string> names = {});
double compatible_rectangle_chamfer(const DisaXmlDocument& doc, std::size_t node,
                                    std::string_view field, ArrayView<std::string> names = {});
}
