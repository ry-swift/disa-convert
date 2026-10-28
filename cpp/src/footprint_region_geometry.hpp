#pragma once

#include "disa_face_geometry.hpp"
#include "disa_converter/sexpr.hpp"
#include <string_view>

namespace disa_converter::detail {
struct FootprintFillLayer {
  int subclass_class = 0;
  int subclass_layer = 0;
  std::string_view class_description;
  std::string_view layer_description;
  bool polygon = false;
};
const FootprintFillLayer* footprint_fill_layer(std::string_view source_layer);
std::vector<FootprintKeepoutIR> project_footprint_regions(const DisaFootprintRegionRecord& region,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    const std::string& footprint_name, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_segments, std::size_t& projected_identity_bytes);
std::vector<SExprNode> gftp_region_to_nodes(const FootprintKeepoutIR& region);
}  // namespace disa_converter::detail
