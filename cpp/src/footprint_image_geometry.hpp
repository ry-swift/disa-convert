#pragma once

#include "footprint_region_geometry.hpp"
#include "disa_xml_document.hpp"

namespace disa_converter::detail {
DisaFootprintImageRecord read_footprint_image_record(const DisaXmlDocument& document,
    std::size_t node, std::string id, std::optional<std::string> uuid);
std::vector<FootprintKeepoutIR> project_footprint_image(const DisaFootprintImageRecord& image,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    const std::string& footprint_name, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_segments, std::size_t& projected_identity_bytes);
}  // namespace disa_converter::detail
