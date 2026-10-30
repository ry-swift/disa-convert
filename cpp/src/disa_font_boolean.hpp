#pragma once
#include "disa_face_geometry.hpp"
#include <span>

namespace disa_converter::detail {
std::vector<std::vector<Point2D>> font_face_boolean(std::span<const DisaFaceGeometry> faces,
    const std::optional<std::array<double, 4>>& rectangle, std::size_t max_segments, std::size_t& work,
    std::optional<std::size_t> intersection_begin = std::nullopt);
}
