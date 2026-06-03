#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"

#include <string>

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>
#endif

namespace {

using kicad_interop::test::read_fixture;
using kicad_interop::test::require;

bool has_code(const kicad_interop::CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code && diagnostic.severity == "blocking") return true;
  }
  return false;
}

void rebuilds_json_dsym_batch_to_kicad_symbol_library() {
  const auto source = read_fixture("video_schlib_VCC.json.dsym");
  const kicad_interop::SymbolCommandRequest request{
      .command = "convert",
      .input = "json-dir",
      .input_format = "disa-json-dsym",
      .formats = {"kicad-symbol-lib"},
      .batch_files = {{"video_schlib_VCC.json.dsym", source}},
      .input_directory_name = "json-dir",
      .source_bytes = source.size(),
      .space = 2,
  };
  const auto result = kicad_interop::run_symbol_command(request, {});
  require(result.ok, "Expected JSON DSYM batch rebuild success.");
  require(result.format_id == "disa-json-dsym", "Expected batch input format id.");
  require(result.artifacts.size() == 1U, "Expected one KiCad artifact.");
  require(result.artifacts.front().filename == "json-dir.kicad_sym", "Expected directory basename artifact.");
  require(result.artifacts.front().content.find("(kicad_symbol_lib") != std::string::npos,
          "Expected KiCad symbol library content.");
}

void compare_source_blocks_batch_semantic_diff() {
  const auto source = read_fixture("video_schlib_VCC.json.dsym");
  const kicad_interop::SymbolCommandRequest request{
      .command = "convert",
      .input = "json-dir",
      .input_format = "disa-json-dsym",
      .formats = {"kicad-symbol-lib"},
      .compare_source = read_fixture("tlp250.kicad_sym"),
      .compare_source_name = "tlp250.kicad_sym",
      .batch_files = {{"video_schlib_VCC.json.dsym", source}},
      .input_directory_name = "json-dir",
      .source_bytes = source.size(),
      .space = 2,
  };
  const auto result = kicad_interop::run_symbol_command(request, {});
  require(!result.ok, "Expected compare-source semantic diff failure.");
  require(result.artifacts.empty(), "Expected no artifacts after semantic diff failure.");
  require(has_code(result, "SEMANTIC_DIFF"), "Expected SEMANTIC_DIFF diagnostic.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
TEST(DisaBatch, RebuildsJsonDsymBatchToKicadSymbolLibrary) {
  rebuilds_json_dsym_batch_to_kicad_symbol_library();
}
TEST(DisaBatch, CompareSourceBlocksBatchSemanticDiff) { compare_source_blocks_batch_semantic_diff(); }
#else
int main() {
  return kicad_interop::test::run_fallback(
      rebuilds_json_dsym_batch_to_kicad_symbol_library,
      compare_source_blocks_batch_semantic_diff);
}
#endif
