#pragma once

#include "disa_converter/disa.hpp"

namespace disa_converter::detail {

std::optional<SymbolGraphic> ellipse_graphic(const DisaSymbolEllipseRecord& ellipse,
                                           std::vector<DisaDiagnostic>* diagnostics, const std::string& path);

}  // namespace disa_converter::detail
