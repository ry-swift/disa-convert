#pragma once

#include "disa_face_geometry.hpp"
#include "disa_converter/sexpr.hpp"
#include <string_view>

namespace disa_converter::detail {
struct KeepoutRule {
  const char* option;
  const char* flag;
};
inline constexpr KeepoutRule kNativeKeepoutRules[]{
    {"Route", "tracks"}, {"Via", "vias"}, {"Pad", "pads"}, {"Pour", "copperpour"}};

bool supported_region_option(std::string_view option);
inline bool uses_keepout_layer_alias(const DisaFootprintRegionRecord& region) {
  return region.region_type == "Keepout" && region.layer == "KEEPOUT";
}
FootprintDiagnostic keepout_layer_warning(const DisaFootprintRegionRecord& region);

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
