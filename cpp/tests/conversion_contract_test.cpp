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
  for (const auto& fixture : {std::string("video_schlib_VCC.json.dsym"),
                              std::string("video_schlib_VCC.xml.dsym")}) {
    const auto source = read_fixture(fixture);
    const auto result = disa_converter::run_conversion({
        .input_name = fixture,
        .input_format = "auto",
        .output_format = "auto",
        .source_bytes = source.size(),
    }, source);
    require(result.ok, "Expected DSYM conversion success: " + fixture);
    require(result.artifacts.size() == 1U, "Expected one GSYM artifact.");
    require(result.artifacts.front().format_id == "gsch-symbol-lib", "Expected GSYM format id.");
    require(result.artifacts.front().filename == "video_schlib_VCC.gsym", "Expected GSYM filename.");
    require(result.artifacts.front().content.find("(gsch_symbol_lib") != std::string::npos,
            "Expected GSYM root node.");
    require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GSYM.");
  }
}

void converts_dfoo_to_gftp_without_forbidden_fields() {
  for (const auto& fixture : {std::string("BUSPCI.json.dfoo"), std::string("BUSPCI.xml.dfoo")}) {
    const auto source = read_fixture(fixture);
    const auto result = disa_converter::run_conversion({
        .input_name = fixture,
        .input_format = "auto",
        .output_format = "auto",
        .source_bytes = source.size(),
    }, source);
    require(result.ok, "Expected DFOO conversion success: " + fixture);
    require(result.artifacts.size() == 1U, "Expected one GFTP artifact.");
    require(result.artifacts.front().format_id == "gftp-footprint", "Expected GFTP format id.");
    require(result.artifacts.front().filename == "BUSPCI.gftp", "Expected GFTP filename.");
    require(result.artifacts.front().content.find("(footprint") != std::string::npos,
            "Expected GFTP root node.");
    require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GFTP.");
  }
}

void blocks_cross_kind_output() {
  const auto source = read_fixture("video_schlib_VCC.json.dsym");
  const auto result = disa_converter::run_conversion({
      .input_name = "video_schlib_VCC.json.dsym",
      .input_format = "disa-json-dsym",
      .output_format = "gftp-footprint",
      .source_bytes = source.size(),
  }, source);
  require(!result.ok, "Expected cross-kind output to fail.");
  require(result.exit_code == 2, "Expected argument exit code for incompatible formats.");
  require(result.artifacts.empty(), "Failed conversion must not publish artifacts.");
}

}  // namespace

int main() {
  try {
    converts_dsym_to_gsym_without_forbidden_fields();
    converts_dfoo_to_gftp_without_forbidden_fields();
    blocks_cross_kind_output();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
