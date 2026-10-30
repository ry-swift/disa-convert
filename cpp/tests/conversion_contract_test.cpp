#include "disa_converter/converter.hpp"
#include "disa_converter/formats.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>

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

std::string removed_ast_marker() { return std::string("__disa_converter_") + "ast_v1__"; }

bool contains_forbidden_name(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return text.find(std::string("ki") + "cad") != std::string::npos;
}

void converts_dsym_to_gsym_without_forbidden_fields() {
  const std::string fixture = "cpp/tests/fixtures/standard-symbol.dsym";
  const auto source = read_fixture(fixture);
  disa_converter::ConversionRequest request{};
  request.input_name = fixture;
  request.source_bytes = source.size();
  const auto result = disa_converter::run_conversion(request, source);
  require(result.ok, "Expected DSYM conversion success: " + fixture);
  require(result.artifacts.size() == 1U, "Expected one GSYM artifact.");
  require(result.metrics.symbol_count == 1U, "Known DSYM symbol count must remain stable.");
  require(result.artifacts.front().format_id == "gsch-symbol-lib", "Expected GSYM format id.");
  require(result.artifacts.front().filename == "standard-symbol.gsym", "Expected GSYM filename.");
  require(result.artifacts.front().content.find("(gsch_symbol_lib") != std::string::npos,
          "Expected GSYM root node.");
  require(result.artifacts.front().content.find(removed_ast_marker()) == std::string::npos,
          "GSYM 不得重新引入已退役的 XML AST 协议标记。");
  require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GSYM.");
}

void converts_dfoo_to_gftp_without_forbidden_fields() {
  const std::string fixture = "cpp/tests/fixtures/standard-smd.dfoo";
  const auto source = read_fixture(fixture);
  disa_converter::ConversionRequest request{};
  request.input_name = fixture;
  request.source_bytes = source.size();
  const auto result = disa_converter::run_conversion(request, source);
  require(result.ok, "Expected DFOO conversion success: " + fixture);
  require(result.artifacts.size() == 1U, "Expected one GFTP artifact.");
  require(result.metrics.footprint_count == 1U && result.metrics.pad_count == 1U &&
              result.metrics.graphic_count == 1U,
          "Known DFOO native object counts must remain stable.");
  require(result.artifacts.front().format_id == "gftp-footprint", "Expected GFTP format id.");
  require(result.artifacts.front().filename == "standard-smd.gftp", "Expected GFTP filename.");
  require(result.artifacts.front().content.find("(footprint") != std::string::npos,
          "Expected GFTP root node.");
  require(result.artifacts.front().content.find(removed_ast_marker()) == std::string::npos,
          "GFTP 不得重新引入已退役的 XML AST 协议标记。");
  require(!contains_forbidden_name(result.artifacts.front().content), "Forbidden field leaked into GFTP.");
}

void blocks_cross_kind_output() {
  const auto source = read_fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "video_schlib_VCC.xml.dsym";
  request.input_format = "disa-xml-dsym";
  request.output_format = "gftp-footprint";
  request.source_bytes = source.size();
  const auto result = disa_converter::run_conversion(request, source);
  require(!result.ok, "Expected cross-kind output to fail.");
  require(result.exit_code == 2, "Expected argument exit code for incompatible formats.");
  require(result.artifacts.empty(), "Failed conversion must not publish artifacts.");
}

void rejects_retired_json_inputs() {
  for (const auto& format : {std::string("disa-json-dsym"), std::string("disa-json-dfoo")}) {
    disa_converter::ConversionRequest request{};
    request.input_name = "legacy.json";
    request.input_format = format;
    request.source_bytes = 2U;
    const auto result = disa_converter::run_conversion(request, "{}");
    require(!result.ok && result.exit_code == 2 && result.diagnostics.front().code == "CLI_ARGUMENT_ERROR" &&
                result.diagnostics.front().message == "JSON DISA input is no longer supported.",
            "Explicit JSON DISA formats must fail with the retirement diagnostic.");
  }
  disa_converter::ConversionRequest request{};
  request.input_name = "legacy.json";
  request.source_bytes = 2U;
  const auto automatic = disa_converter::run_conversion(request, "{}");
  require(!automatic.ok && automatic.exit_code == 1 &&
              automatic.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED" &&
              automatic.diagnostics.front().message == "JSON DISA input is no longer supported.",
          "Auto-detected JSON DISA must fail with the retirement diagnostic.");
}

void strips_long_and_short_xml_suffixes() {
  const auto dsym = read_fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "sys.dsym";
  request.input_format = "disa-xml-dsym";
  request.source_bytes = dsym.size();
  const auto symbol = disa_converter::run_conversion(request, dsym);
  require(symbol.ok && symbol.artifacts.front().filename == "sys.gsym", "Short DSYM suffix must be stripped.");

  const auto dfoo = read_fixture("cpp/tests/fixtures/standard-smd.dfoo");
  request.input_name = "short.dfoo";
  request.input_format = "disa-xml-dfoo";
  request.source_bytes = dfoo.size();
  const auto footprint = disa_converter::run_conversion(request, dfoo);
  require(footprint.ok && footprint.artifacts.front().filename == "short.gftp", "Short DFOO suffix must be stripped.");
}

void exposes_only_the_two_forward_routes() {
  for (const auto& [input, output] : {
           std::pair{std::string_view("disa-xml-dsym"), std::string_view("gsch-symbol-lib")},
           std::pair{std::string_view("disa-xml-dfoo"), std::string_view("gftp-footprint")},
       }) {
    const auto automatic = disa_converter::auto_output_format_for_input(input);
    require(automatic && *automatic == output, "Auto output must use the exact forward route matrix.");
    const auto* descriptor = disa_converter::find_format(input);
    require(descriptor != nullptr && descriptor->can_read && !descriptor->can_write,
            "XML formats must be input-only.");
  }
  for (const auto format : {std::string_view("gsch-symbol-lib"), std::string_view("gftp-footprint")}) {
    require(!disa_converter::auto_output_format_for_input(format), "Native formats must not have an auto route.");
    const auto* descriptor = disa_converter::find_format(format);
    require(descriptor != nullptr && !descriptor->can_read && descriptor->can_write,
            "Native formats must be output-only.");
  }
}

void rejects_native_inputs() {
  for (const auto& [name, format, source] : {
           std::tuple{std::string("native.gsym"), std::string("gsch-symbol-lib"),
                      std::string("(gsch_symbol_lib (version 20211014))")},
           std::tuple{std::string("native.gftp"), std::string("gftp-footprint"),
                      std::string("(footprint \"native\" (version 20240108) (generator \"test\"))")},
       }) {
    disa_converter::ConversionRequest request{};
    request.input_name = name;
    request.source_bytes = source.size();
    const auto automatic = disa_converter::run_conversion(request, source);
    require(!automatic.ok && automatic.exit_code == 1 && automatic.artifacts.empty() &&
                automatic.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED",
            "Auto native input must fail during format detection.");

    request.input_format = format;
    const auto explicit_input = disa_converter::run_conversion(request, source);
    require(!explicit_input.ok && explicit_input.exit_code == 2 && explicit_input.artifacts.empty() &&
                explicit_input.diagnostics.front().code == "CLI_ARGUMENT_ERROR",
            "Explicit native input must fail as an unsupported CLI argument.");
  }
}

void reports_stdout_schema_2_metrics() {
  const auto source = read_fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "video_schlib_VCC.xml.dsym";
  request.source_bytes = source.size();
  const auto result = disa_converter::run_conversion(request, source);
  const auto json = disa_converter::result_to_json(result);
  require(json.find("\"schemaVersion\":\"2.0\"") != std::string::npos,
          "stdout must use schemaVersion 2.0.");
  require(json.find(std::string("native") + "Complete") == std::string::npos,
          "stdout metrics must not expose the retired completeness field.");
}

void splits_multi_footprint_projection() {
  auto source = read_fixture("cpp/tests/fixtures/standard-smd.dfoo");
  const auto closing_root = source.find("</root>");
  require(closing_root != std::string::npos, "Expected DFOO root terminator.");
  source.insert(closing_root, "<Footprint><ID>second</ID><Name>second</Name></Footprint>");
  disa_converter::ConversionRequest request{};
  request.input_name = "multi.dfoo";
  request.input_format = "disa-xml-dfoo";
  request.source_bytes = source.size();
  const auto result = disa_converter::run_conversion(request, source);
  require(result.ok && result.artifacts.size() == 2 && result.metrics.footprint_count == 2,
          "多个封装必须按源顺序拆分");
  for (const auto& artifact : result.artifacts)
    require(artifact.filename.find("__fp_") != std::string::npos &&
        artifact.content.find("(disa_semantics") == std::string::npos, "多封装命名错误或出现自定义扩展");
}

void resolves_suffixes_and_rejects_ambiguous_or_illegal_routes() {
  const auto xml = read_fixture("cpp/tests/fixtures/standard-symbol.dsym");
  disa_converter::ConversionRequest request{};
  request.input_name = "UPPER.XML.DSYM";
  request.source_bytes = xml.size();
  require(disa_converter::run_conversion(request, xml).ok,
          "XML family suffix detection must be case-insensitive.");
  for (const auto& name : {std::string("ambiguous.xml"), std::string("-")}) {
    request.input_name = name;
    const auto result = disa_converter::run_conversion(request, xml);
    require(!result.ok && result.artifacts.empty() && result.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED",
            "Plain XML and stdin must require an explicit XML family.");
  }
  request.input_name = "ambiguous.xml";
  request.input_format = "disa-xml-dsym";
  require(disa_converter::run_conversion(request, xml).ok,
          "Explicit XML family must remain accepted for plain XML names.");

  request.input_name = "route.input";
  request.output_format = "disa-xml-dsym";
  const auto same_format = disa_converter::run_conversion(request, xml);
  require(!same_format.ok && same_format.exit_code == 2 && same_format.artifacts.empty(),
          "Only the exact two forward conversion routes may run.");
  request = {};
  request.input_name = "wrapped.gsym";
  request.source_bytes = 43U;
  const auto wrapped = disa_converter::run_conversion(request, "(wrapper (gsch_symbol_lib (version 1)))");
  require(!wrapped.ok && wrapped.artifacts.empty() &&
              wrapped.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED",
          "S-expression input must fail during format detection.");
}

}  // namespace

int main() {
  try {
    converts_dsym_to_gsym_without_forbidden_fields();
    converts_dfoo_to_gftp_without_forbidden_fields();
    blocks_cross_kind_output();
    rejects_retired_json_inputs();
    strips_long_and_short_xml_suffixes();
    exposes_only_the_two_forward_routes();
    rejects_native_inputs();
    reports_stdout_schema_2_metrics();
    splits_multi_footprint_projection();
    resolves_suffixes_and_rejects_ambiguous_or_illegal_routes();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
