#pragma once
#include "disa_face_geometry.hpp"

namespace disa_converter::detail {
DisaFaceGeometry arc_stroke_face(const DisaSymbolArcRecord& arc, double width, std::size_t max_segments);
DisaFaceGeometry general_stroke_face(const DisaStrokeRecord& stroke, const DisaSymbolMaps& maps,
                                    std::size_t max_segments, std::size_t& work);
DisaFaceGeometry union_stroke_faces(const std::vector<DisaFaceGeometry>& faces,
                                   std::size_t max_segments, std::size_t& work);
}
