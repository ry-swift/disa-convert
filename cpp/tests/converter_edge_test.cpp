#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

std::string fixture(const std::string& name) {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/" + name, std::ios::binary);
  if (!input) throw std::runtime_error("Unable to read fixture: " + name);
  std::ostringstream out;
  out << input.rdbuf();
  return out.str();
}

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string forbidden_token() { return std::string("ki") + "cad"; }

bool contains_forbidden(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return value.find(forbidden_token()) != std::string::npos;
}

void merges_dsym_batch_and_splits_dfoo_batch() {
  const auto dsym = fixture("video_schlib_VCC.json.dsym");
  const auto symbols = disa_converter::run_conversion({
      .input_format = "disa-json-dsym",
      .output_format = "auto",
      .batch_files = {{"a.json.dsym", dsym}, {"b.json.dsym", dsym}},
      .input_directory_name = "symbols",
      .source_bytes = dsym.size() * 2U,
  }, {});
  require(symbols.ok && symbols.metrics.symbol_count == 2U, "Expected two merged symbols.");
  require(symbols.artifacts.size() == 1U && symbols.artifacts.front().filename == "symbols.gsym",
          "Expected one directory-named GSYM.");

  const auto dfoo = fixture("BUSPCI.json.dfoo");
  const auto footprints = disa_converter::run_conversion({
      .input_format = "disa-json-dfoo",
      .output_format = "auto",
      .batch_files = {{"BUSPCI.json.dfoo", dfoo}, {"BUSPCI-copy.json.dfoo", dfoo}},
      .input_directory_name = "footprints",
      .source_bytes = dfoo.size() * 2U,
  }, {});
  require(footprints.ok && footprints.artifacts.size() == 2U, "Expected two GFTP artifacts.");
  require(footprints.artifacts[0].filename == "BUSPCI.gftp" &&
              footprints.artifacts[1].filename == "BUSPCI-copy.gftp",
          "Expected source-derived GFTP names.");
}

void rejects_malformed_and_mismatched_input() {
  const auto malformed = disa_converter::run_conversion({.input_name = "bad.json", .source_bytes = 12U},
                                                          "{\"Symbol\":[");
  require(!malformed.ok && malformed.exit_code == 1 && malformed.artifacts.empty(),
          "Malformed input must fail without artifacts.");

  const auto dfoo = fixture("BUSPCI.json.dfoo");
  const auto mismatch = disa_converter::run_conversion({
      .input_name = "BUSPCI.json.dfoo",
      .input_format = "disa-json-dsym",
      .output_format = "gsch-symbol-lib",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require(!mismatch.ok && mismatch.exit_code == 1, "Explicitly mismatched input must fail parsing.");
}

void ignores_legacy_extension_and_keeps_stdout_small() {
  auto source = fixture("video_schlib_VCC.json.dsym");
  const std::string extension = "\"" + forbidden_token() +
                                "InteropLossless\":{\"schemaVersion\":\"1.0\",\"content\":\"old\"},";
  source.insert(source.find('{') + 1U, extension);
  const auto result = disa_converter::run_conversion({
      .input_name = "video_schlib_VCC.json.dsym",
      .input_format = "disa-json-dsym",
      .output_format = "auto",
      .source_bytes = source.size(),
  }, source);
  require(result.ok && !contains_forbidden(result.artifacts.front().content),
          "Unknown legacy extension must not propagate.");
  const auto json = disa_converter::result_to_json(result);
  require(json.find("\"document\"") == std::string::npos, "Removed document field must stay absent.");
  require(!contains_forbidden(json), "stdout must not contain forbidden names.");
}

void detects_xml_kind_from_nodes_not_exact_text() {
  const std::string source =
      "<?xml version=\"1.0\"?><root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Footprint source=\"test\"><ID>f1</ID><Name>minimal</Name></Footprint></root>";
  const auto result = disa_converter::run_conversion({
      .input_name = "minimal.xml.dfoo",
      .input_format = "auto",
      .output_format = "auto",
      .source_bytes = source.size(),
  }, source);
  require(result.ok && result.artifacts.front().format_id == "gftp-footprint",
          "XML auto detection must use document nodes.");
}

void rejects_oversized_input_before_format_detection() {
  std::string source(5U * 1024U * 1024U + 1U, ' ');
  source.front() = '{';
  const auto result = disa_converter::run_conversion({.input_name = "large.json", .source_bytes = source.size()}, source);
  require(!result.ok && !result.diagnostics.empty() && result.diagnostics.front().code == "DISA_INPUT_TOO_LARGE",
          "Oversized input must stop before document parsing.");
}

}  // namespace

int main() {
  try {
    merges_dsym_batch_and_splits_dfoo_batch();
    rejects_malformed_and_mismatched_input();
    ignores_legacy_extension_and_keeps_stdout_small();
    detects_xml_kind_from_nodes_not_exact_text();
    rejects_oversized_input_before_format_detection();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
