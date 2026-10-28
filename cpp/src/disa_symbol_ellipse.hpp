#pragma once

#include "disa_converter/disa.hpp"

namespace disa_converter::detail {

std::optional<SymbolGraphic> ellipse_graphic(const DisaSymbolEllipseRecord& ellipse,
                                           std::vector<DisaDiagnostic>* diagnostics, const std::string& path,
                                           std::size_t max_segments = 4096U);

}  // namespace disa_converter::detail
