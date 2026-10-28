#pragma once

#include "disa_converter/disa.hpp"
#include "disa_geometry.hpp"
#include "disa_xml_document.hpp"

namespace disa_converter::detail {
std::array<DisaRectangleCorner, 4> read_rectangle_corners(const DisaXmlDocument& doc, std::size_t node,
    std::span<const std::string> names = {});
bool rectangle_has_chamfer(const DisaSymbolRectangleRecord& rectangle);
void validate_rectangle_chamfer(const DisaSymbolRectangleRecord& rectangle);
std::vector<Point2D> rectangle_outline(const DisaSymbolRectangleRecord& rectangle,
    std::size_t max_segments = kGeometryMaxSegments, std::size_t* remaining_work = nullptr);
}  // namespace disa_converter::detail
