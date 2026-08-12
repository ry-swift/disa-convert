#include "test_support.hpp"

#include "kicad_interop/core_contract.hpp"

#include <string>

namespace {

bool has_diagnostic_code(const kicad_interop::CliResult& result, const std::string& code) {
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code == code) return true;
  }
  return false;
}

const char* kDsymWithDfooWords =
    "{\"Symbol\":[{\"ID\":\"s1\",\"Name\":\"X\",\"SubPart\":[{\"Name\":\"1\",\"Shapes\":[]}]}],"
    "\"SymbolAttribute\":[{\"ID\":\"a1\",\"Key\":\"K1\",\"Value\":\"Footprint\"},"
    "{\"ID\":\"a2\",\"Key\":\"K2\",\"Value\":\"PadStack\"}]}";

#if defined(_WIN32)
constexpr const char* kExpectedOs = "windows";
#elif defined(__linux__)
constexpr const char* kExpectedOs = "linux";
#elif defined(__APPLE__)
constexpr const char* kExpectedOs = "macos";
#else
#error "Unsupported test operating system"
#endif

#if defined(_M_X64) || defined(__x86_64__)
constexpr const char* kExpectedArch = "x86_64";
#elif defined(_M_ARM64) || defined(__aarch64__) || defined(__arm64__)
constexpr const char* kExpectedArch = "arm64";
#else
#error "Unsupported test architecture"
#endif

void verifies_version_platform() {
  const auto document = kicad_interop::version_result().document_json;
  kicad_interop::test::require(document.find(std::string("\"os\":\"") + kExpectedOs + '"') != std::string::npos,
                               "Expected normalized operating system in version document.");
  kicad_interop::test::require(
      document.find(std::string("\"arch\":\"") + kExpectedArch + '"') != std::string::npos,
      "Expected normalized architecture in version document.");
}

void verifies_pc_stdout_schema_asset() {
  const auto schema = kicad_interop::test::read_fixture("cpp/contracts/pc-stdout.schema.json");
  kicad_interop::test::require(schema.find("\"schemaVersion\"") != std::string::npos,
                               "Expected schemaVersion in PC stdout schema.");
  kicad_interop::test::require(schema.find("\"exitCode\"") != std::string::npos,
                               "Expected exitCode in PC stdout schema.");
  kicad_interop::test::require(schema.find("\"diagnostics\"") != std::string::npos,
                               "Expected diagnostics in PC stdout schema.");
  kicad_interop::test::require(schema.find("\"artifacts\"") != std::string::npos,
                               "Expected artifacts in PC stdout schema.");
  kicad_interop::test::require(schema.find("\"outputFiles\"") != std::string::npos,
                               "Expected outputFiles in PC stdout schema.");
}

}  // namespace

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>

TEST(CoreContract, DetectsSymbolLibraryEnvelope) {
  const auto result = kicad_interop::inspect_source("(kicad_symbol_lib (version 20251024))");
  EXPECT_TRUE(result.ok);
  EXPECT_EQ(result.schema_version, "1.0");
  EXPECT_EQ(result.exit_code, 0);
  EXPECT_EQ(result.format_id, "kicad-symbol-lib");
  EXPECT_EQ(result.kind, "symbol-library");
  EXPECT_EQ(result.metrics.blocking_diagnostic_count, 0U);

  const auto json = kicad_interop::inspect_source_json("(kicad_symbol_lib (version 20251024))");
  EXPECT_NE(json.find("\"schemaVersion\":\"1.0\""), std::string::npos);
  EXPECT_NE(json.find("\"ok\":true"), std::string::npos);
  EXPECT_NE(json.find("\"formatId\":\"kicad-symbol-lib\""), std::string::npos);
  EXPECT_NE(json.find("\"artifacts\":[]"), std::string::npos);
  EXPECT_NE(json.find("\"outputFiles\":[]"), std::string::npos);
}

TEST(CoreContract, BlocksUnknownEnvelope) {
  const auto result = kicad_interop::inspect_source("not a KiCad document");
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.exit_code, 1);
  EXPECT_EQ(result.metrics.blocking_diagnostic_count, 1U);

  const auto json = kicad_interop::inspect_source_json("not a KiCad document");
  EXPECT_NE(json.find("\"ok\":false"), std::string::npos);
  EXPECT_NE(json.find("\"exitCode\":1"), std::string::npos);
  EXPECT_NE(json.find("\"severity\":\"blocking\""), std::string::npos);
}

TEST(CoreContract, DetectsJsonDsymByTopLevelSymbolArray) {
  const auto result = kicad_interop::inspect_source(kDsymWithDfooWords);
  EXPECT_TRUE(result.ok);
  EXPECT_EQ(result.format_id, "disa-json-dsym");
  EXPECT_EQ(result.kind, "symbol-library");
}

TEST(CoreContract, BlocksAmbiguousJsonDocumentKind) {
  const auto result = kicad_interop::inspect_source("{\"Symbol\":[],\"Footprint\":[]}");
  EXPECT_FALSE(result.ok);
  EXPECT_TRUE(has_diagnostic_code(result, "CPP_AMBIGUOUS_JSON_FORMAT"));
}

TEST(CoreContract, VerifiesPcStdoutSchemaAsset) {
  verifies_pc_stdout_schema_asset();
}

TEST(CoreContract, VersionDocumentIdentifiesBuildPlatform) {
  verifies_version_platform();
}
#else
int main() {
  using kicad_interop::test::require;
  return kicad_interop::test::run_fallback(
      [] {
        const auto symbol = kicad_interop::inspect_source("(kicad_symbol_lib (version 20251024))");
        require(symbol.ok, "Expected KiCad symbol envelope to be accepted.");
        require(symbol.schema_version == "1.0", "Expected schemaVersion 1.0.");
        require(symbol.exit_code == 0, "Expected success exit code 0.");
        require(symbol.format_id == "kicad-symbol-lib", "Expected kicad-symbol-lib format id.");
        require(symbol.kind == "symbol-library", "Expected symbol-library kind.");
        require(symbol.metrics.blocking_diagnostic_count == 0, "Expected no blocking diagnostics.");
        const auto symbol_json = kicad_interop::inspect_source_json("(kicad_symbol_lib (version 20251024))");
        require(symbol_json.find("\"schemaVersion\":\"1.0\"") != std::string::npos, "Expected schemaVersion in JSON.");
        require(symbol_json.find("\"ok\":true") != std::string::npos, "Expected ok true in JSON.");
        require(symbol_json.find("\"formatId\":\"kicad-symbol-lib\"") != std::string::npos,
                "Expected format id in JSON.");
        require(symbol_json.find("\"artifacts\":[]") != std::string::npos, "Expected artifacts array in JSON.");
        require(symbol_json.find("\"outputFiles\":[]") != std::string::npos, "Expected outputFiles array in JSON.");
      },
      [] {
        const auto unknown = kicad_interop::inspect_source("not a KiCad document");
        require(!unknown.ok, "Expected unknown envelope to be blocked.");
        require(unknown.exit_code == 1, "Expected failure exit code 1.");
        require(unknown.metrics.blocking_diagnostic_count == 1, "Expected one blocking diagnostic.");
        const auto unknown_json = kicad_interop::inspect_source_json("not a KiCad document");
        require(unknown_json.find("\"ok\":false") != std::string::npos, "Expected ok false in JSON.");
        require(unknown_json.find("\"exitCode\":1") != std::string::npos, "Expected exitCode 1 in JSON.");
        require(unknown_json.find("\"severity\":\"blocking\"") != std::string::npos,
                "Expected blocking diagnostic in JSON.");
      },
      [] {
        const auto dsym = kicad_interop::inspect_source(kDsymWithDfooWords);
        require(dsym.ok, "Expected JSON DSYM with DFOO words to be accepted.");
        require(dsym.format_id == "disa-json-dsym", "Expected structured JSON detection to choose DSYM.");
        require(dsym.kind == "symbol-library", "Expected symbol-library kind.");
      },
      [] {
        const auto ambiguous = kicad_interop::inspect_source("{\"Symbol\":[],\"Footprint\":[]}");
        require(!ambiguous.ok, "Expected ambiguous DISA JSON to be blocked.");
        require(has_diagnostic_code(ambiguous, "CPP_AMBIGUOUS_JSON_FORMAT"),
                "Expected ambiguous JSON format diagnostic.");
      },
      verifies_pc_stdout_schema_asset,
      verifies_version_platform);
}
#endif
