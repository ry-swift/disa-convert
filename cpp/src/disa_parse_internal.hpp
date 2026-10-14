#pragma once

#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_xml_document.hpp"

namespace disa_converter::detail {
DisaSymbolPackage parse_disa_symbol_package_document(DisaXmlDocument document,
                                                    SymbolLibraryIR* projected_library = nullptr);
DisaFootprintPackage parse_disa_footprint_package_document(DisaXmlDocument document);
SymbolLibraryIR validate_and_project_disa_symbol_package(DisaSymbolPackage& package);
}  // namespace disa_converter::detail
