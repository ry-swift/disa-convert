#pragma once
#include "disa_face_geometry.hpp"

namespace disa_converter::detail {
DisaFaceGeometry arc_stroke_face(const DisaSymbolArcRecord& arc, double width, std::size_t max_segments);
}
