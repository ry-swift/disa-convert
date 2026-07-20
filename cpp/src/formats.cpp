#include "kicad_interop/formats.hpp"

#include <array>

namespace kicad_interop {
namespace {

// 能力表同时承载 public PC 合同和内部扩展能力。`internal_only` 只表示该格式可进入 C++ 架构和
// 回归测试，但不暴露给 PC 合同；DFOO/GFTP 已是 PC footprint 合同，KiCad footprint/IR 仍留在内部。
constexpr std::array<FormatInfo, 12> kFormats{{
    {FormatId::KicadSymbolLib, DocumentKind::SymbolLibrary, "kicad-symbol-lib", "kicad_symbol_lib",
     ".kicad_sym", true, true, false, true, false, false},
    {FormatId::GschSymbolLib, DocumentKind::SymbolLibrary, "gsch-symbol-lib", "gsch_symbol_lib",
     ".gsym", true, true, false, true, false, false},
    {FormatId::KicadSchematic, DocumentKind::Schematic, "kicad-schematic", "kicad_sch",
     ".kicad_sch", true, true, false, false, false, false},
    {FormatId::KicadFootprint, DocumentKind::Footprint, "kicad-footprint", "footprint",
     ".kicad_mod", true, true, false, false, false, true},
    {FormatId::GftpFootprint, DocumentKind::Footprint, "gftp-footprint", "",
     ".gftp", false, true, false, false, false, false},
    {FormatId::SymbolIrJson, DocumentKind::SymbolLibrary, "symbol-ir-json", "",
     ".symbol-ir.json", false, true, false, false, true, false},
    {FormatId::SchematicIrJson, DocumentKind::Schematic, "schematic-ir-json", "",
     ".schematic-ir.json", false, true, false, false, true, false},
    {FormatId::FootprintIrJson, DocumentKind::Footprint, "footprint-ir-json", "",
     ".footprint-ir.json", false, true, false, false, true, true},
    {FormatId::DisaJsonDsym, DocumentKind::SymbolLibrary, "disa-json-dsym", "",
     ".json.dsym", true, true, true, true, false, false},
    {FormatId::DisaXmlDsym, DocumentKind::SymbolLibrary, "disa-xml-dsym", "",
     ".xml.dsym", true, true, true, true, false, false},
    {FormatId::DisaJsonDfoo, DocumentKind::Footprint, "disa-json-dfoo", "",
     ".json.dfoo", true, true, true, false, false, false},
    {FormatId::DisaXmlDfoo, DocumentKind::Footprint, "disa-xml-dfoo", "",
     ".xml.dfoo", true, true, true, false, false, false},
}};

}  // namespace

std::span<const FormatInfo> all_format_infos() {
  return {kFormats.data(), kFormats.size()};
}

std::string_view document_kind_to_string(DocumentKind kind) {
  switch (kind) {
    case DocumentKind::SymbolLibrary:
      return "symbol-library";
    case DocumentKind::Schematic:
      return "schematic";
    case DocumentKind::Footprint:
      return "footprint";
  }
  return "";
}

std::optional<DocumentKind> document_kind_from_string(std::string_view value) {
  for (const auto kind : {DocumentKind::SymbolLibrary, DocumentKind::Schematic, DocumentKind::Footprint}) {
    if (document_kind_to_string(kind) == value) return kind;
  }
  return std::nullopt;
}

std::string_view format_id_to_string(FormatId id) {
  if (const auto* info = find_format(id)) return info->format_id;
  return "";
}

const FormatInfo* find_format(std::string_view format_id) {
  for (const auto& info : kFormats) {
    if (info.format_id == format_id) return &info;
  }
  return nullptr;
}

const FormatInfo* find_format(FormatId id) {
  for (const auto& info : kFormats) {
    if (info.id == id) return &info;
  }
  return nullptr;
}

const FormatInfo* find_format_by_root_token(std::string_view root_token) {
  for (const auto& info : kFormats) {
    if (!info.root_token.empty() && info.root_token == root_token) return &info;
  }
  return nullptr;
}

std::optional<std::string_view> auto_output_format_for_input(std::string_view input_format_id) {
  const auto* info = find_format(input_format_id);
  if (info == nullptr || !info->can_read) return std::nullopt;
  if (info->id == FormatId::DisaJsonDsym || info->id == FormatId::DisaXmlDsym) {
    return format_id_to_string(FormatId::GschSymbolLib);
  }
  if (info->id == FormatId::DisaJsonDfoo || info->id == FormatId::DisaXmlDfoo) {
    return format_id_to_string(FormatId::GftpFootprint);
  }
  return info->format_id;
}

bool is_supported_input_format(std::string_view format_id) {
  if (format_id == "auto") return true;
  const auto* info = find_format(format_id);
  return info != nullptr && info->can_read;
}

std::string_view default_extension_for_format(std::string_view format_id) {
  if (const auto* info = find_format(format_id)) return info->default_extension;
  return ".json";
}

bool supports_scaffold_artifact(DocumentKind kind, std::string_view format_id) {
  const auto* info = find_format(format_id);
  return info != nullptr && info->kind == kind && info->supports_scaffold_artifact;
}

}  // namespace kicad_interop
