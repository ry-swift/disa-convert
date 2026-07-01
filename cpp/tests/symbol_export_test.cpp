#include "../src/ir_json_writer.hpp"

#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <optional>
#include <string>
#include <utility>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

kicad_interop::SymbolLibraryAst parse_library(const std::string& source) {
  return kicad_interop::parse_symbol_library(kicad_interop::parse_s_expr_document(source));
}

void verifies_internal_json_writer_contract() {
  kicad_interop::detail::JsonWriter json(2);
  json.begin_object();
  json.string_field("text", "A\\B\"C\n\t\x01");

  kicad_interop::TextEffects effects;
  effects.font = kicad_interop::TextEffects::Font{};
  effects.font->size = kicad_interop::KicadPoint{1.2, 3.4};
  effects.font->bold = true;
  effects.justify = {"left", "bottom"};
  effects.hidden = false;
  kicad_interop::detail::write_effects_field(json, "effects", std::optional<kicad_interop::TextEffects>(effects));

  kicad_interop::StrokeStyle stroke;
  stroke.width = 0.15;
  stroke.type = "dash";
  stroke.color = {1.0, 2.0, 3.0, 4.0};
  kicad_interop::detail::write_stroke_field(json, std::optional<kicad_interop::StrokeStyle>(stroke));

  json.end_object();
  const auto output = json.str();
  require(output.find("\"text\": \"A\\\\B\\\"C\\n\\t\\u0001\"") != std::string::npos,
          "Expected shared JSON escaping.");
  require(output.find("\"effects\"") < output.find("\"stroke\""),
          "Expected caller-controlled field order to be preserved.");
  require(output.find("\"font\"") < output.find("\"justify\"") && output.find("\"justify\"") < output.find("\"hidden\""),
          "Expected effects field order.");
}

void serializes_symbol_ir_json_without_parser_internals() {
  verifies_internal_json_writer_contract();
  for (const char* fixture : {"tlp250.kicad_sym", "4xxx"}) {
    const auto ast = parse_library(read_fixture(fixture));
    const auto ir = kicad_interop::to_symbol_library_ir(ast);
    const auto json = kicad_interop::serialize_symbol_library_json(ir, 2, true);
    require(json.find("\"symbols\"") != std::string::npos, "Expected symbols JSON field.");
    require(json.find("\"properties\"") != std::string::npos, "Expected properties JSON field.");
    require(json.find("source_text") == std::string::npos, "JSON must not leak source_text.");
    require(json.find("sourceText") == std::string::npos, "JSON must not leak sourceText.");
    require(json.find("\"span\"") == std::string::npos, "JSON must not leak span.");
    require(json.find("unknownEntries") == std::string::npos, "JSON must not leak unknownEntries.");
  }
}

void exports_kicad_and_gsch_text_artifacts() {
  const auto tlp_ast = parse_library(read_fixture("tlp250.kicad_sym"));
  const auto tlp_ir = kicad_interop::to_symbol_library_ir(tlp_ast);
  const auto kicad = kicad_interop::export_symbol_artifacts(
      tlp_ast, tlp_ir, {.formats = {"symbol-ir-json", "kicad-symbol-lib"}, .filename = "tlp250"});
  require(kicad.ok, "Expected KiCad export success.");
  require(kicad.artifacts.size() == 2U, "Expected JSON and KiCad artifacts.");
  require(kicad.artifacts[0].format_id == "symbol-ir-json", "Expected symbol-ir-json artifact.");
  require(kicad.artifacts[1].content.find("(kicad_symbol_lib") != std::string::npos,
          "Expected KiCad symbol root.");
  (void)kicad_interop::parse_s_expr_document(kicad.artifacts[1].content);

  const auto gsch_ast = parse_library(read_fixture("74xGxx"));
  const auto gsch_ir = kicad_interop::to_symbol_library_ir(gsch_ast);
  const auto gsch = kicad_interop::export_symbol_artifacts(
      gsch_ast, gsch_ir, {.formats = {"gsch-symbol-lib"}, .filename = "74xGxx"});
  require(gsch.ok, "Expected GSch export success.");
  require(gsch.artifacts.front().filename == "74xGxx.gsym", "Expected GSym filename.");
  require(gsch.artifacts.front().content.rfind("(gsch_symbol_lib", 0) == 0,
          "Expected GSch symbol root.");
  (void)kicad_interop::parse_s_expr_document(gsch.artifacts.front().content);
}

void blocks_lossy_gsch_unknown_export() {
  const std::string source =
      "(kicad_symbol_lib (version 20251024) (future_root yes) (symbol \"X\""
      " (property \"Reference\" \"U\") (symbol \"X_0_1\")))";
  const auto ast = parse_library(source);
  const auto ir = kicad_interop::to_symbol_library_ir(ast);
  const auto exported = kicad_interop::export_symbol_artifacts(
      ast, ir, {.formats = {"gsch-symbol-lib"}, .filename = "x"});
  require(!exported.ok, "Expected unsupported GSch export to fail.");
  require(exported.artifacts.empty(), "Expected no lossy GSch artifact.");
  require(!exported.diagnostics.empty(), "Expected blocking diagnostic.");
  require(exported.diagnostics.front().code == "UNSUPPORTED_EXPORT", "Expected unsupported export code.");
  require(exported.diagnostics.front().message.find("drop unsupported unknown") != std::string::npos,
          "Expected lossy export message.");
}

void routes_cli_symbol_convert_to_real_artifacts() {
  const kicad_interop::SymbolCommandRequest request{
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"symbol-ir-json"},
      .filename = "tlp250",
      .space = 2,
  };
  const auto result = kicad_interop::run_symbol_command(request, read_fixture("tlp250.kicad_sym"));
  require(result.ok, "Expected symbol command success.");
  require(result.format_id == "kicad-symbol-lib", "Expected input format id to remain KiCad.");
  require(result.artifacts.size() == 1U, "Expected one artifact.");
  require(result.artifacts.front().format_id == "symbol-ir-json", "Expected real symbol JSON artifact.");
  require(result.artifacts.front().content.find("\"semanticStatus\"") == std::string::npos,
          "Expected scaffold metadata to be gone.");
}

void canonical_property_export_omits_hidden_markers() {
  kicad_interop::TextEffects effects;
  effects.font = kicad_interop::TextEffects::Font{};
  effects.font->size = kicad_interop::KicadPoint{1.524, 1.524};
  effects.hidden = true;

  kicad_interop::PropertyIR property;
  property.id = "symbol:X/property:Footprint";
  property.key = "Footprint";
  property.value = "";
  property.at = kicad_interop::KicadAt{0.0, 0.0, 0.0};
  property.hidden = true;
  property.effects = effects;

  kicad_interop::SymbolIR symbol;
  symbol.id = "symbol:X";
  symbol.name = "X";
  symbol.properties.push_back(std::move(property));

  kicad_interop::SymbolLibraryIR library;
  library.symbols.push_back(std::move(symbol));

  const auto kicad = kicad_interop::serialize_kicad_symbol_library_from_ir(library, false);
  require(kicad.find("\"Footprint\"") != std::string::npos, "Expected KiCad property to remain exported.");
  require(kicad.find("(size 1.524 1.524)") != std::string::npos, "Expected KiCad property effects to remain exported.");
  require(kicad.find("hide") == std::string::npos, "Expected KiCad canonical export to omit property hide markers.");
  (void)kicad_interop::parse_s_expr_document(kicad);

  const auto gsch = kicad_interop::serialize_gsch_symbol_library_from_ir(library, false);
  require(gsch.find("\"Footprint\"") != std::string::npos, "Expected GSch property to remain exported.");
  require(gsch.find("(size 1.524 1.524)") != std::string::npos, "Expected GSch property effects to remain exported.");
  require(gsch.find("hide") == std::string::npos, "Expected GSch canonical export to omit property hide markers.");
  (void)kicad_interop::parse_s_expr_document(gsch);
}

void round_trips_kicad_through_gsch_losslessly() {
  const auto source = read_fixture("tlp250.kicad_sym");
  const auto gsch = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.kicad_sym",
      .formats = {"gsch-symbol-lib"},
      .filename = "tlp250",
      .space = 2,
  }, source);
  require(gsch.ok, "Expected KiCad to GSch export success.");
  require(gsch.artifacts.size() == 1U, "Expected one GSch artifact.");
  require(gsch.artifacts.front().content.find("kicad_interop_lossless") != std::string::npos,
          "Expected GSch lossless extension.");

  const auto back = kicad_interop::run_symbol_command({
      .command = "convert",
      .input = "tlp250.gsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = source,
      .compare_source_name = "tlp250.kicad_sym",
      .space = 2,
  }, gsch.artifacts.front().content);
  require(back.ok, "Expected GSch to KiCad compare-source success.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(SymbolExport, SerializesSymbolIrJsonWithoutParserInternals) {
  serializes_symbol_ir_json_without_parser_internals();
}
TEST(SymbolExport, ExportsKicadAndGschTextArtifacts) { exports_kicad_and_gsch_text_artifacts(); }
TEST(SymbolExport, BlocksLossyGschUnknownExport) { blocks_lossy_gsch_unknown_export(); }
TEST(SymbolExport, RoutesCliSymbolConvertToRealArtifacts) { routes_cli_symbol_convert_to_real_artifacts(); }
TEST(SymbolExport, CanonicalPropertyExportOmitsHiddenMarkers) { canonical_property_export_omits_hidden_markers(); }
TEST(SymbolExport, RoundTripsKicadThroughGschLosslessly) { round_trips_kicad_through_gsch_losslessly(); }
#else
int main() {
  return kicad_interop::test::run_fallback(
      serializes_symbol_ir_json_without_parser_internals,
      exports_kicad_and_gsch_text_artifacts,
      blocks_lossy_gsch_unknown_export,
      routes_cli_symbol_convert_to_real_artifacts,
      canonical_property_export_omits_hidden_markers,
      round_trips_kicad_through_gsch_losslessly);
}
#endif
