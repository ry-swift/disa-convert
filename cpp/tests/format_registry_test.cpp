#include "test_support.hpp"

#include "kicad_interop/formats.hpp"

#include <string_view>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

// registry 测试关注“格式事实源”本身，不验证具体 parser/exporter 细节。这样新增格式时维护者可以
// 先在这里看到能力声明是否完整，再由领域测试覆盖具体语义。
using kicad_interop::test::require;

void declares_public_symbol_and_schematic_formats() {
  const auto* symbol = kicad_interop::find_format("kicad-symbol-lib");
  require(symbol != nullptr, "Expected KiCad symbol format in registry.");
  require(symbol->kind == kicad_interop::DocumentKind::SymbolLibrary, "Expected symbol kind.");
  require(symbol->can_read && symbol->can_write, "Expected KiCad symbol read/write capability.");
  require(symbol->supports_compare_source, "Expected symbol compare-source capability.");
  require(symbol->default_extension == ".kicad_sym", "Expected KiCad symbol default extension.");
  const auto* gsch = kicad_interop::find_format("gsch-symbol-lib");
  require(gsch != nullptr, "Expected GSch symbol format in registry.");
  require(gsch->default_extension == ".gsym", "Expected GSch/GSym default extension.");

  const auto* schematic = kicad_interop::find_format("kicad-schematic");
  require(schematic != nullptr, "Expected KiCad schematic format in registry.");
  require(schematic->kind == kicad_interop::DocumentKind::Schematic, "Expected schematic kind.");
  require(!schematic->supports_compare_source, "Schematic compare-source remains unsupported.");
}

void declares_footprint_registry_contracts() {
  const auto* footprint = kicad_interop::find_format("kicad-footprint");
  require(footprint != nullptr, "Expected KiCad footprint format in registry.");
  require(footprint->internal_only, "KiCad footprint must remain an internal capability.");
  require(footprint->default_extension == ".kicad_mod", "Expected footprint extension.");

  const auto* gftp = kicad_interop::find_format("gftp-footprint");
  require(gftp != nullptr, "Expected GFTP footprint format in registry.");
  require(gftp->kind == kicad_interop::DocumentKind::Footprint, "Expected GFTP footprint kind.");
  require(!gftp->can_read && gftp->can_write, "Expected GFTP to be write-only.");
  require(gftp->default_extension == ".gftp", "Expected GFTP extension.");
  require(!gftp->internal_only, "GFTP must be a PC contract output format.");

  const auto* dfoo = kicad_interop::find_format("disa-json-dfoo");
  require(dfoo != nullptr, "Expected JSON DFOO format in registry.");
  require(dfoo->kind == kicad_interop::DocumentKind::Footprint, "Expected DFOO footprint kind.");
  require(dfoo->can_read && dfoo->can_write, "Expected DFOO read/write capability.");
  require(dfoo->supports_directory_input, "Expected DFOO directory input capability.");
  require(!dfoo->internal_only, "JSON DFOO must be a PC contract input format.");

  const auto* xml_dfoo = kicad_interop::find_format("disa-xml-dfoo");
  require(xml_dfoo != nullptr, "Expected XML DFOO format in registry.");
  require(xml_dfoo->can_read && xml_dfoo->can_write, "Expected XML DFOO read/write capability.");
  require(xml_dfoo->supports_directory_input, "Expected XML DFOO directory input capability.");
  require(!xml_dfoo->internal_only, "XML DFOO must be a PC contract input format.");
}

void maps_root_tokens_and_directory_capabilities() {
  const auto* gsch = kicad_interop::find_format_by_root_token("gsch_symbol_lib");
  require(gsch != nullptr && gsch->format_id == "gsch-symbol-lib", "Expected GSch root token mapping.");
  const auto* footprint = kicad_interop::find_format_by_root_token("footprint");
  require(footprint != nullptr && footprint->format_id == "kicad-footprint", "Expected footprint root token mapping.");

  const auto* dsym = kicad_interop::find_format("disa-json-dsym");
  require(dsym != nullptr && dsym->supports_directory_input, "Expected DSYM directory input capability.");
  const auto* dfoo = kicad_interop::find_format("disa-xml-dfoo");
  require(dfoo != nullptr && dfoo->supports_directory_input, "Expected XML DFOO directory input capability.");
  require(kicad_interop::is_supported_input_format("auto"), "Expected auto input format support.");
  require(!kicad_interop::is_supported_input_format("symbol-ir-json"), "IR JSON is not an input format.");
}

void marks_only_ir_formats_as_scaffold_outputs() {
  require(kicad_interop::supports_scaffold_artifact(kicad_interop::DocumentKind::SymbolLibrary, "symbol-ir-json"),
          "Expected symbol IR scaffold support.");
  require(!kicad_interop::supports_scaffold_artifact(kicad_interop::DocumentKind::SymbolLibrary, "kicad-footprint"),
          "Expected cross-kind scaffold output to be blocked.");
}

void maps_auto_output_formats_from_input_formats() {
  require(kicad_interop::auto_output_format_for_input("kicad-symbol-lib") == "kicad-symbol-lib",
          "Expected KiCad symbol auto output to preserve format.");
  require(kicad_interop::auto_output_format_for_input("gsch-symbol-lib") == "gsch-symbol-lib",
          "Expected GSch symbol auto output to preserve format.");
  require(kicad_interop::auto_output_format_for_input("kicad-schematic") == "kicad-schematic",
          "Expected KiCad schematic auto output to preserve format.");
  require(kicad_interop::auto_output_format_for_input("disa-json-dsym") == "disa-json-dsym",
          "Expected JSON DSYM auto output to preserve format.");
  require(kicad_interop::auto_output_format_for_input("disa-xml-dsym") == "disa-xml-dsym",
          "Expected XML DSYM auto output to preserve format.");
  require(kicad_interop::auto_output_format_for_input("disa-json-dfoo") == "gftp-footprint",
          "Expected JSON DFOO auto output to use GFTP.");
  require(kicad_interop::auto_output_format_for_input("disa-xml-dfoo") == "gftp-footprint",
          "Expected XML DFOO auto output to use GFTP.");
  require(kicad_interop::auto_output_format_for_input("kicad-footprint") == "kicad-footprint",
          "Expected internal KiCad footprint auto output to preserve format.");
  require(!kicad_interop::auto_output_format_for_input("symbol-ir-json"),
          "Expected write-only IR format to have no auto output mapping.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(FormatRegistry, DeclaresPublicSymbolAndSchematicFormats) { declares_public_symbol_and_schematic_formats(); }
TEST(FormatRegistry, DeclaresFootprintRegistryContracts) { declares_footprint_registry_contracts(); }
TEST(FormatRegistry, MapsRootTokensAndDirectoryCapabilities) { maps_root_tokens_and_directory_capabilities(); }
TEST(FormatRegistry, MarksOnlyIrFormatsAsScaffoldOutputs) { marks_only_ir_formats_as_scaffold_outputs(); }
TEST(FormatRegistry, MapsAutoOutputFormatsFromInputFormats) { maps_auto_output_formats_from_input_formats(); }
#else
int main() {
  return kicad_interop::test::run_fallback(
      declares_public_symbol_and_schematic_formats,
      declares_footprint_registry_contracts,
      maps_root_tokens_and_directory_capabilities,
      marks_only_ir_formats_as_scaffold_outputs,
      maps_auto_output_formats_from_input_formats);
}
#endif
