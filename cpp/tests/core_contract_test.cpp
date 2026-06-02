#include "kicad_interop/core_contract.hpp"

#ifdef KICAD_INTEROP_CPP_HAS_GTEST
#include <gtest/gtest.h>

TEST(CoreContract, DetectsSymbolLibraryEnvelope) {
  const auto result = kicad_interop::inspect_source("(kicad_symbol_lib (version 20251024))");
  EXPECT_TRUE(result.ok);
  EXPECT_EQ(result.format_id, "kicad-symbol-lib");
  EXPECT_EQ(result.kind, "symbol-library");
  EXPECT_EQ(result.metrics.blocking_diagnostic_count, 0U);
}

TEST(CoreContract, BlocksUnknownEnvelope) {
  const auto result = kicad_interop::inspect_source("not a KiCad document");
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.metrics.blocking_diagnostic_count, 1U);
}
#else
#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char* message) {
  if (!condition) {
    std::cerr << message << '\n';
    std::exit(1);
  }
}

}  // namespace

int main() {
  const auto symbol = kicad_interop::inspect_source("(kicad_symbol_lib (version 20251024))");
  require(symbol.ok, "Expected KiCad symbol envelope to be accepted.");
  require(symbol.format_id == "kicad-symbol-lib", "Expected kicad-symbol-lib format id.");
  require(symbol.kind == "symbol-library", "Expected symbol-library kind.");
  require(symbol.metrics.blocking_diagnostic_count == 0, "Expected no blocking diagnostics.");

  const auto unknown = kicad_interop::inspect_source("not a KiCad document");
  require(!unknown.ok, "Expected unknown envelope to be blocked.");
  require(unknown.metrics.blocking_diagnostic_count == 1, "Expected one blocking diagnostic.");
  return 0;
}
#endif

