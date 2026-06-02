#pragma once

#include "kicad_interop/symbol.hpp"

#include <optional>
#include <string>
#include <vector>

namespace kicad_interop {

constexpr std::string_view kDisaSymbolPackageXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";

struct DisaDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct DisaPinRecord {
  std::string id;
  std::string electrical_type = "Power";
  KicadAt at;
  double length = 0.0;
  bool visible = true;
  std::string name;
  std::string number;
};

struct DisaSymbolRecord {
  std::string id;
  std::string name;
  std::vector<DisaPinRecord> pins;
};

struct DisaSymbolPackage {
  std::string format_id;
  std::vector<DisaSymbolRecord> symbols;
  std::vector<DisaDiagnostic> diagnostics;
};

DisaSymbolPackage parse_disa_symbol_package_json(std::string_view source);
DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source);
SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package);
std::string serialize_disa_symbol_package_json(const SymbolIR& symbol, int space = 2,
                                               bool trailing_newline = true);
std::string serialize_disa_symbol_package_xml(const SymbolIR& symbol, bool trailing_newline = true);
SymbolExportResult export_disa_symbol_artifacts(const SymbolLibraryIR& ir, const SymbolExportOptions& options,
                                                std::string_view format_id);
bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package);

}  // namespace kicad_interop
