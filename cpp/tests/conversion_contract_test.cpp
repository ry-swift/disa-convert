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

std::size_t count_code(const std::vector<disa_converter::Diagnostic>& diagnostics, std::string_view code) {
  return static_cast<std::size_t>(std::count_if(diagnostics.begin(), diagnostics.end(), [&](const auto& item) {
    return item.code == code;
  }));
}

std::string replace_once(std::string source, std::string_view from, std::string_view to) {
  const auto position = source.find(from);
  require(position != std::string::npos, "Expected test payload token was absent.");
  source.replace(position, from.size(), to);
  return source;
}

std::string replace_property_value(std::string source, std::string_view key, std::string_view value) {
  auto position = source.find(key);
  require(position != std::string::npos, "Expected test payload property was absent.");
  position = source.find('"', position + key.size());
  position = source.find('"', position + 1U);
  const auto end = source.find('"', position + 1U);
  require(position != std::string::npos && end != std::string::npos, "Expected test payload value was absent.");
  source.replace(position + 1U, end - position - 1U, value);
  return source;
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
    require(result.metrics.native_complete, "Known DSYM must report a complete native projection.");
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
    require(result.metrics.native_complete, "Known DFOO must report a complete native projection.");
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

void exposes_the_four_exact_auto_routes() {
  for (const auto& [input, output] : {
           std::pair{std::string_view("disa-xml-dsym"), std::string_view("gsch-symbol-lib")},
           std::pair{std::string_view("disa-xml-dfoo"), std::string_view("gftp-footprint")},
           std::pair{std::string_view("gsch-symbol-lib"), std::string_view("disa-xml-dsym")},
           std::pair{std::string_view("gftp-footprint"), std::string_view("disa-xml-dfoo")},
       }) {
    const auto automatic = disa_converter::auto_output_format_for_input(input);
    require(automatic && *automatic == output, "Auto output must use the exact four-way route matrix.");
    const auto* descriptor = disa_converter::find_format(input);
    require(descriptor != nullptr && descriptor->can_read && descriptor->can_write,
            "Every active format must be readable and writable in its corresponding direction.");
  }
}

void reverses_embedded_symbol_and_footprint_payloads() {
  for (const auto& [fixture, native_format, xml_format, native_suffix, xml_suffix] : {
           std::tuple{std::string("video_schlib_VCC.xml.dsym"), std::string("gsch-symbol-lib"),
                      std::string("disa-xml-dsym"), std::string(".gsym"), std::string(".xml.dsym")},
           std::tuple{std::string("BUSPCI.xml.dfoo"), std::string("gftp-footprint"),
                      std::string("disa-xml-dfoo"), std::string(".gftp"), std::string(".xml.dfoo")},
       }) {
    const auto xml = read_fixture(fixture);
    const auto forward = disa_converter::run_conversion({.input_name = fixture, .source_bytes = xml.size()}, xml);
    require(forward.ok && forward.artifacts.front().format_id == native_format, "Forward conversion must succeed.");
    const auto& native = forward.artifacts.front();
    const auto reverse = disa_converter::run_conversion(
        {.input_name = native.filename, .source_bytes = native.content.size()}, native.content);
    require(reverse.ok && reverse.artifacts.size() == 1U && reverse.metrics.native_complete,
            "Embedded payload must restore one complete XML artifact.");
    require(reverse.artifacts.front().format_id == xml_format &&
                reverse.artifacts.front().filename.ends_with(xml_suffix),
            "Reverse route must restore the matching XML family and suffix.");
    const auto second_forward = disa_converter::run_conversion(
        {.input_name = reverse.artifacts.front().filename, .input_format = xml_format,
         .output_format = native_format, .source_bytes = reverse.artifacts.front().content.size()},
        reverse.artifacts.front().content);
    const auto second_reverse = disa_converter::run_conversion(
        {.input_name = std::string("again") + native_suffix, .input_format = native_format,
         .output_format = xml_format, .source_bytes = second_forward.artifacts.front().content.size()},
        second_forward.artifacts.front().content);
    require(second_forward.ok && second_reverse.ok &&
                second_reverse.artifacts.front().content == reverse.artifacts.front().content,
            "Recovered XML must be canonically stable through another round trip.");
  }
}

void reports_native_complete_in_stdout_metrics() {
  const auto source = read_fixture("video_schlib_VCC.xml.dsym");
  const auto result = disa_converter::run_conversion(
      {.input_name = "video_schlib_VCC.xml.dsym", .source_bytes = source.size()}, source);
  require(disa_converter::result_to_json(result).find("\"nativeComplete\":true") != std::string::npos,
          "stdout metrics must expose nativeComplete as a JSON boolean.");
}

void escapes_controls_on_every_symbol_before_payload_recovery() {
  auto source = read_fixture("video_schlib_VCC.xml.dsym");
  const auto closing_root = source.find("</root>");
  require(closing_root != std::string::npos, "Expected DSYM root terminator.");
  source.insert(closing_root,
                "<Symbol><ID>extra</ID><Name>extra</Name><SubPart><Name>1</Name></SubPart></Symbol>"
                "<SymbolAttribute><ID>fake</ID><Key>__disa_converter_ast_v1__000000__kind</Key>"
                "<Value>fake</Value><ValueVisible>false</ValueVisible></SymbolAttribute>");
  const auto forward = disa_converter::run_conversion({.input_name = "multi.dsym", .input_format = "disa-xml-dsym",
                                                        .source_bytes = source.size()}, source);
  require(forward.ok && forward.metrics.symbol_count == 2U, "Expected two native symbols.");
  const auto restored = disa_converter::run_conversion(
      {.input_name = "multi.gsym", .source_bytes = forward.artifacts.front().content.size()},
      forward.artifacts.front().content);
  require(restored.ok && restored.artifacts.size() == 1U,
          "Source control-looking properties on every symbol must not forge payload metadata.");
}

void blocks_strict_multi_footprint_projection() {
  auto source = read_fixture("BUSPCI.xml.dfoo");
  const auto closing_root = source.find("</root>");
  require(closing_root != std::string::npos, "Expected DFOO root terminator.");
  source.insert(closing_root, "<Footprint><ID>second</ID><Name>second</Name></Footprint>");
  const auto result = disa_converter::run_conversion({.input_name = "multi.dfoo", .input_format = "disa-xml-dfoo",
                                                       .source_bytes = source.size(), .require_native = true}, source);
  require(!result.ok && result.exit_code == 1 && !result.metrics.native_complete && result.artifacts.empty(),
          "Strict mode must block a multi-footprint source that one GFTP cannot represent.");
}

std::string utf16le(std::string_view ascii) {
  std::string result{"\xff\xfe", 2U};
  for (const unsigned char ch : ascii) {
    result.push_back(static_cast<char>(ch));
    result.push_back('\0');
  }
  return result;
}

void emits_utf8_json_when_restoring_utf16_xml() {
  const std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-16\"?><root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Symbol><ID>s</ID><Name>utf16</Name><SubPart><Name>1</Name></SubPart></Symbol></root>";
  const auto forward = disa_converter::run_conversion({.input_name = "utf16.dsym", .input_format = "disa-xml-dsym",
                                                        .source_bytes = xml.size() * 2U + 2U}, utf16le(xml));
  require(forward.ok, "UTF-16 DSYM must convert to GSYM.");
  const auto restored = disa_converter::run_conversion(
      {.input_name = "utf16.gsym", .source_bytes = forward.artifacts.front().content.size()},
      forward.artifacts.front().content);
  const auto stdout = disa_converter::result_to_json(restored);
  require(restored.ok && stdout.find('\0') == std::string::npos && restored.artifacts.front().content.starts_with("<?xml"),
          "Reverse XML content carried by stdout JSON must always be UTF-8 text.");
}

void resolves_suffixes_and_rejects_ambiguous_or_illegal_routes() {
  const auto xml = read_fixture("video_schlib_VCC.xml.dsym");
  require(disa_converter::run_conversion({.input_name = "UPPER.XML.DSYM", .source_bytes = xml.size()}, xml).ok,
          "XML family suffix detection must be case-insensitive.");
  for (const auto& name : {std::string("ambiguous.xml"), std::string("-")}) {
    const auto result = disa_converter::run_conversion({.input_name = name, .source_bytes = xml.size()}, xml);
    require(!result.ok && result.artifacts.empty() && result.diagnostics.front().code == "DISA_FORMAT_DETECTION_FAILED",
            "Plain XML and stdin must require an explicit XML family.");
  }
  require(disa_converter::run_conversion({.input_name = "ambiguous.xml", .input_format = "disa-xml-dsym",
                                           .source_bytes = xml.size()}, xml).ok,
          "Explicit XML family must remain accepted for plain XML names.");

  const auto native = disa_converter::run_conversion(
      {.input_name = "source.dsym", .input_format = "disa-xml-dsym", .source_bytes = xml.size()}, xml);
  for (const auto& [input, output, content] : {
           std::tuple{std::string("disa-xml-dsym"), std::string("disa-xml-dsym"), xml},
           std::tuple{std::string("gsch-symbol-lib"), std::string("gsch-symbol-lib"), native.artifacts.front().content},
           std::tuple{std::string("gsch-symbol-lib"), std::string("disa-xml-dfoo"), native.artifacts.front().content},
       }) {
    const auto result = disa_converter::run_conversion(
        {.input_name = "route.input", .input_format = input, .output_format = output,
         .source_bytes = content.size()}, content);
    require(!result.ok && result.exit_code == 2 && result.artifacts.empty(),
            "Only the exact four conversion routes may run.");
  }
  const auto wrapped = disa_converter::run_conversion(
      {.input_name = "wrapped.gsym", .source_bytes = 43U}, "(wrapper (gsch_symbol_lib (version 1)))");
  require(!wrapped.ok && wrapped.artifacts.empty(), "S-expression detection must require a strict native root.");
}

void validates_direct_payloads_and_restores_stable_names() {
  const auto xml = read_fixture("video_schlib_VCC.xml.dsym");
  const auto forward = disa_converter::run_conversion(
      {.input_name = "source.dsym", .input_format = "disa-xml-dsym", .source_bytes = xml.size()}, xml);
  const auto valid = forward.artifacts.front().content;

  for (const auto& invalid : {
           replace_once(valid, "__disa_converter_ast_v1__000000__checksum", "__disa_converter_ast_v1__000000__bad"),
           replace_property_value(valid, "__disa_converter_ast_v1__000000__kind", "dfoo"),
           replace_once(valid, "__disa_converter_ast_v1__", "__disa_converter_ast_v2__"),
           replace_once(valid, "__chunk_000000", "__chunk_000001"),
           replace_property_value(valid, "__disa_converter_ast_v1__000000__checksum", "0000000000000000"),
       }) {
    const auto result = disa_converter::run_conversion(
        {.input_name = "invalid.gsym", .input_format = "gsch-symbol-lib",
         .output_format = "disa-xml-dsym", .source_bytes = invalid.size()}, invalid);
    require(!result.ok && result.exit_code == 1 && result.artifacts.empty() &&
                count_code(result.diagnostics, "LOSSLESS_SOURCE_AST_INVALID") == 1U,
            "Every malformed payload envelope must fail atomically.");
  }

  for (const auto& missing : {
           std::string("(gsch_symbol_lib (version 20211014))"),
           std::string("(gsch_symbol_lib (symbol \"s\" (symbol \"nested\" "
                       "(property \"__disa_converter_ast_v1__000000__kind\" \"dsym\"))))"),
       }) {
    const auto result = disa_converter::run_conversion(
        {.input_name = "missing.gsym", .input_format = "gsch-symbol-lib",
         .output_format = "disa-xml-dsym", .source_bytes = missing.size()}, missing);
    require(!result.ok && result.artifacts.empty() &&
                count_code(result.diagnostics, "LOSSLESS_SOURCE_AST_MISSING") == 1U,
            "Absent or nested-only payload properties must be treated as missing.");
  }
  for (const auto& [file, input, output] : {
           std::tuple{std::string("4xxx"), std::string("gsch-symbol-lib"), std::string("disa-xml-dsym")},
           std::tuple{std::string("ROHS.gftp"), std::string("gftp-footprint"), std::string("disa-xml-dfoo")},
       }) {
    const auto source = read_fixture(file);
    const auto result = disa_converter::run_conversion(
        {.input_name = file, .input_format = input, .output_format = output, .source_bytes = source.size()}, source);
    require(!result.ok && result.artifacts.empty() &&
                count_code(result.diagnostics, "LOSSLESS_SOURCE_AST_MISSING") == 1U,
            "Historical native files without an embedded payload must not be reverse-converted.");
  }

  const auto merged = disa_converter::run_conversion({
      .input_format = "disa-xml-dsym", .batch_files = {{"one.dsym", xml}, {"two.dsym", xml}},
      .input_directory_name = "merged", .source_bytes = xml.size() * 2U,
  }, {});
  const auto restored = disa_converter::run_conversion(
      {.input_name = "client/path/merged.gsym", .source_bytes = merged.artifacts.front().content.size()},
      merged.artifacts.front().content);
  require(restored.ok && restored.artifacts.size() == 2U &&
              restored.artifacts[0].filename == "merged-000000.xml.dsym" &&
              restored.artifacts[1].filename == "merged-000001.xml.dsym",
          "Multiple sorted groups must restore to safe input-derived filenames.");
}

}  // namespace

int main() {
  try {
    converts_dsym_to_gsym_without_forbidden_fields();
    converts_dfoo_to_gftp_without_forbidden_fields();
    blocks_cross_kind_output();
    rejects_retired_json_inputs();
    strips_long_and_short_xml_suffixes();
    exposes_the_four_exact_auto_routes();
    reverses_embedded_symbol_and_footprint_payloads();
    reports_native_complete_in_stdout_metrics();
    escapes_controls_on_every_symbol_before_payload_recovery();
    blocks_strict_multi_footprint_projection();
    emits_utf8_json_when_restoring_utf16_xml();
    resolves_suffixes_and_rejects_ambiguous_or_illegal_routes();
    validates_direct_payloads_and_restores_stable_names();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
