#pragma once
#include "disa_face_geometry.hpp"
#include "disa_converter/array_view.hpp"

namespace disa_converter::detail {
std::vector<std::vector<Point2D>> font_face_boolean(ArrayView<DisaFaceGeometry> faces,
    const std::optional<std::array<double, 4>>& rectangle, std::size_t max_segments, std::size_t& work,
    std::optional<std::size_t> intersection_begin = std::nullopt);
}
