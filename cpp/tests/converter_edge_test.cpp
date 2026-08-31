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

void classifies_unknown_extensions_without_guessing_references() {
  const auto harmless = minimal_symbol(
      "<Future><ID>x</ID><Payload>1</Payload></Future>"
      "<SymbolAttribute><ID>a</ID><Key>Part Number</Key><Value>x</Value><Extra>one</Extra><Extra>two</Extra>"
      "</SymbolAttribute><Text2D><ID>t</ID><Text>x</Text></Text2D>");
  const auto harmless_package = disa_converter::parse_disa_symbol_package_xml(harmless);
  require(!disa_converter::has_blocking_disa_diagnostic(harmless_package),
          "Literal Value/Text fields matching an object ID must not create reference edges.");
  require(count_code(harmless_package.diagnostics, "UNSUPPORTED_DISA_OBJECT_TYPE") == 1U,
          "Unreferenced unknown objects must produce one warning.");
  require(count_code(harmless_package.diagnostics, "UNMAPPED_DISA_FIELD") == 1U,
          "Repeated unknown leaves of the same object type/path must be deduplicated.");

  const auto reachable = minimal_symbol("<Future><ID>x</ID></Future>", "<Shapes>x</Shapes>");
  const auto reachable_package = disa_converter::parse_disa_symbol_package_xml(reachable);
  require(disa_converter::has_blocking_disa_diagnostic(reachable_package) &&
              count_code(reachable_package.diagnostics, "UNSUPPORTED_DISA_OBJECT_TYPE") == 1U,
          "Unknown objects reached from Symbol.Shapes must block.");

  const auto footprint = xml_root("<Footprint><ID>f</ID><Name>test</Name><Shapes>x</Shapes></Footprint>"
                                  "<FootprintImage><ID>x</ID><Payload>raw</Payload></FootprintImage>");
  const auto footprint_package = disa_converter::parse_disa_footprint_package_xml(footprint);
  require(disa_converter::has_blocking_footprint_diagnostic(footprint_package) &&
              count_code(footprint_package.diagnostics, "UNSUPPORTED_DISA_OBJECT_TYPE") == 1U,
          "Unknown objects reached from Footprint.Shapes must block.");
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
    projects_ellipses_and_accepts_attribute_shapes();
    validates_only_declared_symbol_references();
    classifies_unknown_extensions_without_guessing_references();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
