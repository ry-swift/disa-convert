#pragma once

#include "disa_symbol_geometry.hpp"
#include "disa_xml_document.hpp"

namespace disa_converter::detail {

std::vector<DisaXmlDiagnostic> validate_symbol_attachment(
    const DisaXmlDocument& document, std::size_t node, std::span<const std::string> names = {});

std::optional<SymbolGraphic> graphic_from_symbol_attachment(
    const DisaSymbolAttachmentRecord& attachment, const DisaSymbolMaps& maps,
    std::vector<DisaDiagnostic>* diagnostics, std::string path,
    std::size_t max_curve_segments = 4096);

}  // namespace disa_converter::detail
