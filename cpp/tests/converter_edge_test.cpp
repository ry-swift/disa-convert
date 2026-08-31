#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>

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

template <typename Diagnostic>
std::size_t count_code(const std::vector<Diagnostic>& diagnostics, std::string_view code) {
  return static_cast<std::size_t>(std::count_if(diagnostics.begin(), diagnostics.end(), [&](const auto& diagnostic) {
    return diagnostic.code == code;
  }));
}

std::string xml_root(std::string body) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + std::move(body) +
         "</root>";
}

std::string minimal_symbol(std::string objects, std::string shapes = {}) {
  return xml_root(std::move(objects) + "<Symbol><ID>s</ID><Name>test</Name><SubPart><Name>1</Name>" +
                  std::move(shapes) + "</SubPart></Symbol>");
}

void projects_ellipses_and_accepts_attribute_shapes() {
  const auto equal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>3</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>"
      "<SymbolAttribute><ID>a</ID><Key>Part Number</Key><Value>ABC</Value><ValueVisible>false</ValueVisible>"
      "</SymbolAttribute>",
      "<Shapes>sh</Shapes><Shapes>a</Shapes>");
  const auto result = disa_converter::run_conversion({.input_name = "equal.dsym",
                                                       .input_format = "disa-xml-dsym",
                                                       .output_format = "auto",
                                                       .source_bytes = equal.size()},
                                                      equal);
  require(result.ok && result.artifacts.size() == 1U, "Equal-radius ellipse and attribute shape must convert.");
  require(result.artifacts.front().content.find("(circle") != std::string::npos,
          "Equal-radius ellipse must produce a GSYM circle.");

  const auto unequal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>4</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>",
      "<Shapes>sh</Shapes>");
  const auto package = disa_converter::parse_disa_symbol_package_xml(unequal);
  require(count_code(package.diagnostics, "UNSUPPORTED_SYMBOL_ELLIPSE") == 1U,
          "Non-circular ellipse must be rejected explicitly.");
}

void validates_only_declared_symbol_references() {
  const auto missing = minimal_symbol({}, "<Shapes>missing</Shapes>");
  require(count_code(disa_converter::parse_disa_symbol_package_xml(missing).diagnostics,
                     "MISSING_OBJECT_REFERENCE") == 1U,
          "Declared dangling references must block.");

  const auto wrong_type = minimal_symbol("<FontDefinition><ID>font</ID></FontDefinition>",
                                         "<Shapes>font</Shapes>");
  require(count_code(disa_converter::parse_disa_symbol_package_xml(wrong_type).diagnostics,
                     "UNSUPPORTED_DISA_OBJECT_TYPE") == 1U,
          "Declared references must reject an existing object of the wrong type.");

  const auto empty_id = minimal_symbol("<Circle2D><ID></ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
                                       "<Radius>1</Radius></Circle2D>");
  require(count_code(disa_converter::parse_disa_symbol_package_xml(empty_id).diagnostics, "XML_MALFORMED") == 1U,
          "Supported top-level objects require non-empty IDs.");

  const auto duplicate = minimal_symbol("<Circle2D><ID>dup</ID></Circle2D><Rectangle><ID>dup</ID></Rectangle>");
  require(count_code(disa_converter::parse_disa_symbol_package_xml(duplicate).diagnostics,
                     "DUPLICATE_DISA_ID") == 1U,
          "Duplicate IDs must propagate from the shared XML layer.");
}

void publishes_partial_placeholders_for_arbitrary_xml() {
  const std::string arbitrary = "<customer:anything xmlns:customer=\"urn:customer\"><unknown x=\"1\"/></customer:anything>";
  for (const auto& [input_format, marker] :
       {std::pair{std::string("disa-xml-dsym"), std::string("(gsch_symbol_lib")},
        std::pair{std::string("disa-xml-dfoo"), std::string("(footprint")}}) {
    const auto result = disa_converter::run_conversion({.input_name = "arbitrary.xml",
                                                         .input_format = input_format,
                                                         .source_bytes = arbitrary.size()},
                                                        arbitrary);
    require(result.ok && result.exit_code == 0 && result.artifacts.size() == 1U,
            "Arbitrary valid XML must publish a partial artifact when the input family is explicit.");
    require(count_code(result.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U,
            "Partial conversion must emit one aggregate warning.");
    require(!result.metrics.native_complete, "Partial conversion must report nativeComplete=false.");
    require(disa_converter::result_to_json(result).find("\"nativeComplete\":false") != std::string::npos,
            "Partial stdout metrics must encode nativeComplete as false.");
    require(result.artifacts.front().content.find(marker) != std::string::npos,
            "Partial conversion must publish a parseable target root.");
    require(result.artifacts.front().content.find("__disa_converter_status") != std::string::npos &&
                result.artifacts.front().content.find("__disa_converter_ast_v1__000000__chunk_000000") !=
                    std::string::npos,
            "Partial artifact must carry status and complete AST chunks.");
  }
}

void enforces_require_native_atomically() {
  const std::string arbitrary = "<customer:anything xmlns:customer=\"urn:customer\"><unknown/></customer:anything>";
  for (const auto& format : {std::string("disa-xml-dsym"), std::string("disa-xml-dfoo")}) {
    const auto strict = disa_converter::run_conversion({.input_name = "arbitrary.xml",
                                                         .input_format = format,
                                                         .source_bytes = arbitrary.size(),
                                                         .require_native = true}, arbitrary);
    require(!strict.ok && strict.exit_code == 1 && strict.artifacts.empty() &&
                count_code(strict.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U &&
                strict.diagnostics.back().severity == "blocking",
            "Strict single conversion must block partial DSYM and DFOO artifacts.");
  }

  for (const auto& [format, file_name, known] : {
           std::tuple{std::string("disa-xml-dsym"), std::string("known.dsym"),
                      fixture("video_schlib_VCC.xml.dsym")},
           std::tuple{std::string("disa-xml-dfoo"), std::string("known.dfoo"), fixture("BUSPCI.xml.dfoo")},
       }) {
    const auto batch = disa_converter::run_conversion({
        .input_format = format,
        .batch_files = {{file_name, known}, {"partial.xml", arbitrary}},
        .input_directory_name = "batch",
        .source_bytes = known.size() + arbitrary.size(),
        .require_native = true,
    }, {});
    require(!batch.ok && batch.exit_code == 1 && batch.artifacts.empty() && !batch.metrics.native_complete,
            "Strict DSYM and DFOO batches must publish nothing when any source is partial.");
  }
}

void downgrades_unknown_or_invalid_active_semantics() {
  const auto reachable = minimal_symbol("<Future><ID>x</ID></Future>", "<Shapes>x</Shapes>");
  const auto unknown = disa_converter::run_conversion({.input_name = "unknown.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = reachable.size()},
                                                       reachable);
  require(unknown.ok && count_code(unknown.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U,
          "Unknown active symbol objects must downgrade to partial.");

  const auto invalid_number = minimal_symbol(
      "<Pin><ID>p</ID><PinLength>bad</PinLength><PinName>a</PinName><PinNumber>a</PinNumber></Pin>"
      "<SymbolAttribute><ID>a</ID><Key>Pin Name</Key><Value>P</Value></SymbolAttribute>",
      "<Shapes>p</Shapes>");
  const auto invalid = disa_converter::run_conversion({.input_name = "invalid.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = invalid_number.size()},
                                                       invalid_number);
  require(invalid.ok && count_code(invalid.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U,
          "Invalid active numeric values must downgrade to partial.");

  const auto unequal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>4</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>",
      "<Shapes>sh</Shapes>");
  const auto ellipse = disa_converter::run_conversion({.input_name = "ellipse.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = unequal.size()},
                                                       unequal);
  require(ellipse.ok && ellipse.artifacts.front().content.find("(circle") == std::string::npos,
          "Non-circular ellipse must not leak a lossy native circle.");
}

void falls_back_after_gftp_safety_failure() {
  const auto unsafe = xml_root(
      "<Circle2D><ID>hole</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>0.5</Radius></Circle2D>"
      "<Rectangle><ID>rect</ID><Position><X>0</X><Y>0</Y></Position><Width>1</Width><Height>1</Height>"
      "</Rectangle><PadShape><ID>shape</ID><Shape>rect</Shape></PadShape>"
      "<PadStack><ID>stack</ID><Name>stack</Name><PadStackType>through-pin</PadStackType>"
      "<LayerPadShape><Layer>TopLayer</Layer><RegularPad>shape</RegularPad></LayerPadShape>"
      "<Drill><HoleShape>hole</HoleShape><Plated>false</Plated></Drill></PadStack>"
      "<Pad><ID>pad</ID><Location><X>0</X><Y>0</Y></Location><PadNumber>1</PadNumber>"
      "<PadStack>stack</PadStack></Pad><Footprint><ID>fp</ID><Name>unsafe</Name><Pad>pad</Pad></Footprint>");
  const auto result = disa_converter::run_conversion({.input_name = "unsafe.dfoo",
                                                       .input_format = "disa-xml-dfoo",
                                                       .source_bytes = unsafe.size()},
                                                      unsafe);
  require(result.ok && count_code(result.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U,
          "SAFE-06 exporter failures must become safe partial artifacts.");
  require(result.artifacts.front().content.find("(pad ") == std::string::npos,
          "Unsafe manufacturing pads must not enter the partial GFTP.");
}

void escapes_source_control_properties() {
  const auto symbol = minimal_symbol(
      "<SymbolAttribute><ID>a</ID><Key>__disa_converter_status</Key><Value>complete</Value>"
      "<ValueVisible>false</ValueVisible></SymbolAttribute>"
      "<SymbolAttribute><ID>b</ID><Key>__disa_converter_warning</Key><Value>none</Value>"
      "<ValueVisible>false</ValueVisible></SymbolAttribute>"
      "<SymbolAttribute><ID>c</ID><Key>__disa_converter_ast_v1__000000__kind</Key><Value>fake</Value>"
      "<ValueVisible>false</ValueVisible></SymbolAttribute>",
      "<Shapes>a</Shapes><Shapes>b</Shapes><Shapes>c</Shapes>");
  const auto result = disa_converter::run_conversion({.input_name = "spoof.dsym",
                                                       .input_format = "disa-xml-dsym",
                                                       .source_bytes = symbol.size()},
                                                      symbol);
  require(result.ok && result.artifacts.front().content.find("source:__disa_converter_status") != std::string::npos,
          "Source control-looking symbol properties must be escaped.");
  require(result.artifacts.front().content.find("source:__disa_converter_warning") != std::string::npos &&
              result.artifacts.front().content.find("source:__disa_converter_ast_v1__000000__kind") !=
                  std::string::npos,
          "Source AST and warning properties must also be escaped.");
  require(result.artifacts.front().content.find("__disa_converter_ast_v1__000000__kind") != std::string::npos,
          "Real payload controls must still be appended after escaped source properties.");

  const auto footprint = xml_root(
      "<Text2D><ID>t</ID><Text>fake</Text></Text2D>"
      "<FootprintAttribute><ID>a</ID><Key>__disa_converter_warning</Key><Value>fake</Value>"
      "<Layer>TopSilkscreenLayer</Layer><Text>t</Text></FootprintAttribute>"
      "<Footprint><ID>f</ID><Name>spoof</Name><Shapes>a</Shapes></Footprint>");
  const auto footprint_result = disa_converter::run_conversion({.input_name = "spoof.dfoo",
                                                                  .input_format = "disa-xml-dfoo",
                                                                  .source_bytes = footprint.size()},
                                                                 footprint);
  require(footprint_result.ok &&
              footprint_result.artifacts.front().content.find("source:__disa_converter_warning") != std::string::npos,
          "Source control-looking footprint properties must be escaped.");
}

void merges_dsym_batch_and_splits_dfoo_batch() {
  const auto dsym = fixture("video_schlib_VCC.xml.dsym");
  const auto symbols = disa_converter::run_conversion({
      .input_format = "disa-xml-dsym",
      .output_format = "auto",
      .batch_files = {{"a.xml.dsym", dsym}, {"b.dsym", dsym}},
      .input_directory_name = "symbols",
      .source_bytes = dsym.size() * 2U,
  }, {});
  require(symbols.ok && symbols.metrics.symbol_count == 2U, "Expected two merged symbols.");
  require(symbols.artifacts.size() == 1U && symbols.artifacts.front().filename == "symbols.gsym",
          "Expected one directory-named GSYM.");

  const auto dfoo = fixture("BUSPCI.xml.dfoo");
  const auto footprints = disa_converter::run_conversion({
      .input_format = "disa-xml-dfoo",
      .output_format = "auto",
      .batch_files = {{"BUSPCI.xml.dfoo", dfoo}, {"BUSPCI-copy.dfoo", dfoo}},
      .input_directory_name = "footprints",
      .source_bytes = dfoo.size() * 2U,
  }, {});
  require(footprints.ok && footprints.artifacts.size() == 2U, "Expected two GFTP artifacts.");
  require(footprints.artifacts[0].filename == "BUSPCI.gftp" &&
              footprints.artifacts[1].filename == "BUSPCI-copy.gftp",
          "Expected source-derived GFTP names.");
}

void rejects_malformed_and_honors_explicit_family() {
  const auto malformed = disa_converter::run_conversion({.input_name = "bad.dsym", .source_bytes = 8U},
                                                          "<root><");
  require(!malformed.ok && malformed.exit_code == 1 && malformed.artifacts.empty(),
          "Malformed input must fail without artifacts.");

  const auto dfoo = fixture("BUSPCI.xml.dfoo");
  const auto mismatch = disa_converter::run_conversion({
      .input_name = "BUSPCI.xml.dfoo",
      .input_format = "disa-xml-dsym",
      .output_format = "gsch-symbol-lib",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require(mismatch.ok && count_code(mismatch.diagnostics, "PARTIAL_NATIVE_PROJECTION") == 1U &&
              mismatch.artifacts.front().format_id == "gsch-symbol-lib",
          "Explicit input family must produce a safe partial artifact for other valid XML.");
}

void keeps_stdout_small() {
  const auto source = fixture("video_schlib_VCC.xml.dsym");
  const auto result = disa_converter::run_conversion({
      .input_name = "video_schlib_VCC.xml.dsym",
      .input_format = "disa-xml-dsym",
      .output_format = "auto",
      .source_bytes = source.size(),
  }, source);
  require(result.ok && !contains_forbidden(result.artifacts.front().content), "XML conversion must stay clean.");
  const auto json = disa_converter::result_to_json(result);
  require(json.find("\"document\"") == std::string::npos, "Removed document field must stay absent.");
  require(!contains_forbidden(json), "stdout must not contain forbidden names.");
}

void detects_xml_kind_from_suffix() {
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
          "XML auto detection must use the case-insensitive family suffix.");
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
    rejects_malformed_and_honors_explicit_family();
    keeps_stdout_small();
    detects_xml_kind_from_suffix();
    rejects_oversized_input_before_format_detection();
    projects_ellipses_and_accepts_attribute_shapes();
    validates_only_declared_symbol_references();
    publishes_partial_placeholders_for_arbitrary_xml();
    enforces_require_native_atomically();
    downgrades_unknown_or_invalid_active_semantics();
    falls_back_after_gftp_safety_failure();
    escapes_source_control_properties();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
