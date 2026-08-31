#include "disa_converter/converter.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

std::string read_fixture(const std::string& path) {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/" + path, std::ios::binary);
  if (!input) throw std::runtime_error("Unable to read fixture: " + path);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

bool contains_forbidden_name(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return text.find(std::string("ki") + "cad") != std::string::npos;
}

void converts_dsym_to_gsym_without_forbidden_fields() {
  const std::string fixture = "video_schlib_VCC.xml.dsym";
  const auto source = read_fixture(fixture);
    const auto result = disa_converter::run_conversion({
        .input_name = fixture,
        .input_format = "auto",
        .output_format = "auto",
        .source_bytes = source.size(),
    }, source);
    require(result.ok, "Expected DSYM conversion success: " + fixture);
    require(result.artifacts.size() == 1U, "Expected one GSYM artifact.");
    require(result.metrics.symbol_count == 1U, "Known DSYM symbol count must remain stable.");
    require(result.artifacts.front().format_id == "gsch-symbol-lib", "Expected GSYM format id.");
    require(result.artifacts.front().filename == "video_schlib_VCC.gsym", "Expected GSYM filename.");
    require(result.artifacts.front().content.find("(gsch_symbol_lib") != std::string::npos,
            "Expected GSYM root node.");
    require(result.artifacts.front().content.find("__disa_converter_ast_v1__000000__kind") != std::string::npos,
            "Expected embedded DSYM AST payload.");
    require(result.artifacts.front().content.find("__disa_converter_status") == std::string::npos,
            "Known DSYM must remain a complete native projection.");
    require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GSYM.");
}

void converts_dfoo_to_gftp_without_forbidden_fields() {
  const std::string fixture = "BUSPCI.xml.dfoo";
  const auto source = read_fixture(fixture);
    const auto result = disa_converter::run_conversion({
        .input_name = fixture,
        .input_format = "auto",
        .output_format = "auto",
        .source_bytes = source.size(),
    }, source);
    require(result.ok, "Expected DFOO conversion success: " + fixture);
    require(result.artifacts.size() == 1U, "Expected one GFTP artifact.");
    require(result.metrics.footprint_count == 1U && result.metrics.pad_count == 120U &&
                result.metrics.graphic_count == 10U,
            "Known DFOO native object counts must remain stable.");
    require(result.artifacts.front().format_id == "gftp-footprint", "Expected GFTP format id.");
    require(result.artifacts.front().filename == "BUSPCI.gftp", "Expected GFTP filename.");
    require(result.artifacts.front().content.find("(footprint") != std::string::npos,
            "Expected GFTP root node.");
    require(result.artifacts.front().content.find("__disa_converter_ast_v1__000000__kind") != std::string::npos,
            "Expected embedded DFOO AST payload.");
    require(result.artifacts.front().content.find("__disa_converter_status") == std::string::npos,
            "Known DFOO must remain a complete native projection.");
    require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GFTP.");
}

void blocks_cross_kind_output() {
  const auto source = read_fixture("video_schlib_VCC.xml.dsym");
  const auto result = disa_converter::run_conversion({
      .input_name = "video_schlib_VCC.xml.dsym",
      .input_format = "disa-xml-dsym",
      .output_format = "gftp-footprint",
      .source_bytes = source.size(),
  }, source);
  require(!result.ok, "Expected cross-kind output to fail.");
  require(result.exit_code == 2, "Expected argument exit code for incompatible formats.");
  require(result.artifacts.empty(), "Failed conversion must not publish artifacts.");
}

void rejects_retired_json_inputs() {
  for (const auto& format : {std::string("disa-json-dsym"), std::string("disa-json-dfoo")}) {
    const auto result = disa_converter::run_conversion({.input_name = "legacy.json", .input_format = format,
                                                         .source_bytes = 2U}, "{}");
    require(!result.ok && result.exit_code == 2 && result.diagnostics.front().code == "CLI_ARGUMENT_ERROR" &&
                result.diagnostics.front().message == "JSON DISA input is no longer supported.",
            "Explicit JSON DISA formats must fail with the retirement diagnostic.");
  }
  const auto automatic = disa_converter::run_conversion({.input_name = "legacy.json", .source_bytes = 2U}, "{}");
  require(!automatic.ok && automatic.exit_code == 1 &&
              automatic.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED" &&
              automatic.diagnostics.front().message == "JSON DISA input is no longer supported.",
          "Auto-detected JSON DISA must fail with the retirement diagnostic.");
}

void strips_long_and_short_xml_suffixes() {
  const auto dsym = read_fixture("video_schlib_VCC.xml.dsym");
  const auto symbol = disa_converter::run_conversion({.input_name = "sys.dsym", .input_format = "disa-xml-dsym",
                                                       .source_bytes = dsym.size()}, dsym);
  require(symbol.ok && symbol.artifacts.front().filename == "sys.gsym", "Short DSYM suffix must be stripped.");

  const auto dfoo = read_fixture("BUSPCI.xml.dfoo");
  const auto footprint = disa_converter::run_conversion({.input_name = "short.dfoo",
                                                          .input_format = "disa-xml-dfoo",
                                                          .source_bytes = dfoo.size()}, dfoo);
  require(footprint.ok && footprint.artifacts.front().filename == "short.gftp", "Short DFOO suffix must be stripped.");
}

}  // namespace

int main() {
  try {
    converts_dsym_to_gsym_without_forbidden_fields();
    converts_dfoo_to_gftp_without_forbidden_fields();
    blocks_cross_kind_output();
    rejects_retired_json_inputs();
    strips_long_and_short_xml_suffixes();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
