#pragma once

#include "disa_converter/footprint.hpp"
#include "disa_symbol_geometry.hpp"

namespace disa_converter::detail {
struct DisaFaceGeometry {
  std::vector<Point2D> outline;
  std::vector<std::vector<Point2D>> holes;
  bool approximated = false;
  bool seams_normalized = false;
  bool point_contacts = false;  // 仅解析Stroke允许外环和内洞共享精确相切点。
};

DisaFaceGeometry sample_disa_face(const std::string& reference,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    std::size_t max_segments, std::size_t& remaining_work);
void validate_disa_face(const DisaFaceGeometry& face, std::size_t& remaining_work);
std::vector<std::vector<Point2D>> decompose_disa_face(const DisaFaceGeometry& face,
    std::size_t max_segments, std::size_t& remaining_work);
}  // namespace disa_converter::detail
