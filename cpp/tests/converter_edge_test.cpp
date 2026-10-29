#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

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

bool has_native_hidden_property(const std::string& content, std::string_view key, std::string_view value) {
  const auto parsed = disa_converter::parse_s_expr_document(content);
  for (const auto& symbol : parsed.expressions.front().items) {
    if (!symbol.is_list() || symbol.items.empty() || symbol.items.front().value != "symbol") continue;
    for (const auto& property : symbol.items) {
      if (!property.is_list() || property.items.size() < 3 || property.items[0].value != "property" ||
          property.items[1].value != key || property.items[2].value != value) continue;
      for (const auto& effects : property.items) {
        if (!effects.is_list() || effects.items.empty() || effects.items.front().value != "effects") continue;
        if (std::any_of(effects.items.begin(), effects.items.end(), [](const auto& item) {
          return item.is_atom() && item.value == "hide";
        })) return true;
      }
    }
  }
  return false;
}

void projects_ellipses_and_blocks_static_attributes() {
  const auto equal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>3</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>",
      "<Shapes>sh</Shapes>");
  const auto result = disa_converter::run_conversion({.input_name = "equal.dsym",
                                                       .input_format = "disa-xml-dsym",
                                                       .output_format = "auto",
                                                       .source_bytes = equal.size()},
                                                      equal);
  require(result.ok && result.artifacts.size() == 1U, "Equal-radius ellipse must convert.");
  require(result.artifacts.front().content.find("(circle") != std::string::npos,
          "Equal-radius ellipse must produce a GSYM circle.");

  const auto attributed = minimal_symbol(
      "<SymbolAttribute><ID>a</ID><Key>Part Number</Key><Value>ABC</Value><ValueVisible>false</ValueVisible>"
      "</SymbolAttribute>", "<Shapes>a</Shapes>");
  const auto static_property = disa_converter::run_conversion(
      {.input_name = "static.dsym", .input_format = "disa-xml-dsym"}, attributed);
  require(static_property.ok && static_property.artifacts.size() == 1 &&
              has_native_hidden_property(static_property.artifacts.front().content, "Part Number", "ABC"),
          "单部件属性已有原生可编辑表达，不应误作静态部件属性阻断");

  const auto unequal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>4</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>",
      "<Shapes>sh</Shapes>");
  const auto package = disa_converter::parse_disa_symbol_package_xml(unequal);
  require(!disa_converter::has_blocking_disa_diagnostic(package) &&
          count_code(package.diagnostics, "SYMBOL_ELLIPSE_APPROXIMATED") == 1U,
          "Non-circular ellipse must convert with an approximation warning.");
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

void require_blocked(const disa_converter::CliResult& result, std::string_view code,
                     std::string_view category = {}) {
  const auto diagnostic = std::find_if(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& item) {
    return item.code == code;
  });
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty(),
          "Incomplete conversion must fail without artifacts.");
  require(diagnostic != result.diagnostics.end() && diagnostic->severity == "blocking" &&
              (category.empty() || diagnostic->category == category),
          "Incomplete conversion must preserve its specific blocking diagnostic.");
  require(disa_converter::result_to_json(result).find(std::string("PARTIAL_NATIVE_") + "PROJECTION") ==
              std::string::npos,
          "Aggregate partial diagnostics must not appear.");
}

void blocks_arbitrary_xml() {
  const std::string arbitrary = "<customer:anything xmlns:customer=\"urn:customer\"><unknown/></customer:anything>";
  for (const auto& format : {std::string("disa-xml-dsym"), std::string("disa-xml-dfoo")}) {
    const auto result = disa_converter::run_conversion({.input_name = "arbitrary.xml",
                                                         .input_format = format,
                                                         .source_bytes = arbitrary.size()}, arbitrary);
    require_blocked(result, "XML_NAMESPACE_MISMATCH");
  }
}

void blocks_unknown_or_invalid_active_semantics() {
  const auto reachable = minimal_symbol("<Future><ID>x</ID></Future>", "<Shapes>x</Shapes>");
  const auto unknown = disa_converter::run_conversion({.input_name = "unknown.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = reachable.size()},
                                                       reachable);
  require_blocked(unknown, "DISA_EXTENSION_UNSUPPORTED");

  const auto invalid_number = minimal_symbol(
      "<Pin><ID>p</ID><PinLength>bad</PinLength><PinName>a</PinName><PinNumber>a</PinNumber></Pin>"
      "<SymbolAttribute><ID>a</ID><Key>Pin Name</Key><Value>P</Value></SymbolAttribute>",
      "<Shapes>p</Shapes>");
  const auto invalid = disa_converter::run_conversion({.input_name = "invalid.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = invalid_number.size()},
                                                       invalid_number);
  require_blocked(invalid, "INVALID_DISA_NUMBER");

  const auto unequal = minimal_symbol(
      "<Ellipse2D><ID>e</ID><CenterPoint><X>1</X><Y>2</Y></CenterPoint><RadiusX>3</RadiusX>"
      "<RadiusY>4</RadiusY></Ellipse2D><SymbolShape><ID>sh</ID><Shape>e</Shape></SymbolShape>",
      "<Shapes>sh</Shapes>");
  const auto ellipse = disa_converter::run_conversion({.input_name = "ellipse.dsym",
                                                        .input_format = "disa-xml-dsym",
                                                        .source_bytes = unequal.size()},
                                                       unequal);
  require(ellipse.ok && ellipse.exit_code == 0 && ellipse.artifacts.size() == 1U &&
          count_code(ellipse.diagnostics, "SYMBOL_ELLIPSE_APPROXIMATED") == 1U,
          "Non-circular ellipse must produce a complete artifact with a warning.");
}

void converts_extended_dfoo_with_rectangular_hole() {
  const auto source = xml_root(
      "<Rectangle><ID>slot</ID><Position><X>0</X><Y>0</Y></Position><Width>0.5</Width><Height>0.25</Height>"
      "<Rotation>1.5707963267948966</Rotation></Rectangle>"
      "<Rectangle><ID>rect</ID><Position><X>0</X><Y>0</Y></Position><Width>2</Width><Height>1</Height>"
      "</Rectangle><Rectangle><ID>zero</ID><Width>0</Width><Height>0</Height></Rectangle>"
      "<Rectangle><ID>outline</ID><Position><X>0</X><Y>0</Y></Position><Width>4</Width><Height>2</Height>"
      "</Rectangle><Circle2D><ID>circle</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
      "<Radius>1</Radius></Circle2D><PadShape><ID>shape</ID><Shape>rect</Shape></PadShape>"
      "<PadShape><ID>noPaste</ID><Shape>zero</Shape></PadShape>"
      "<PadStack><ID>stack</ID><Name>stack</Name><PadStackType>through-pin</PadStackType>"
      "<LayerPadShape><Layer>TopLayer</Layer><RegularPad>shape</RegularPad></LayerPadShape>"
      "<LayerPadShape><Layer>TopPasteMaskLayer</Layer><RegularPad>noPaste</RegularPad></LayerPadShape>"
      "<Drill><HoleShape>slot</HoleShape><Plated>false</Plated><DrillArray><X>0</X><Y>0</Y></DrillArray>"
      "</Drill></PadStack>"
      "<Pad><ID>pad</ID><Location><X>0</X><Y>0</Y></Location><PadNumber>1</PadNumber>"
      "<PadStack>stack</PadStack></Pad><Text2D><ID>text</ID><Text>LABEL</Text><OriginPoint><X>1</X><Y>2</Y>"
      "</OriginPoint><FontSize>1</FontSize></Text2D><FootprintText><ID>label</ID>"
      "<Layer>ComponentBodyLayer</Layer><Text>text</Text></FootprintText>"
      "<FootprintLine><ID>line</ID><Layer>PinSolderingLayer</Layer><LineWidth>0.1</LineWidth>"
      "<Shape>outline</Shape></FootprintLine><Polygon2D><ID>polygon</ID><Outline>circle</Outline></Polygon2D>"
      "<FootprintRegion><ID>region</ID><Layer>MultipleLayer</Layer><RegionType>Fill</RegionType>"
      "<Shape>polygon</Shape></FootprintRegion><Footprint><ID>fp</ID><Name>extended</Name><Pad>pad</Pad>"
      "<Shapes>label</Shapes><Shapes>line</Shapes><Shapes>region</Shapes></Footprint>");
  const auto result = disa_converter::run_conversion({.input_name = "rectangular-hole.dfoo",
                                                       .input_format = "disa-xml-dfoo",
                                                       .source_bytes = source.size()},
                                                      source);
  require(result.ok && result.exit_code == 0 && result.artifacts.size() == 1U,
          "已有扩展图形与真矩形孔必须完整转换");
  const auto& content = result.artifacts.front().content;
  require(content.find("(type 3)") != std::string::npos && content.find("(size 250000 500000)") != std::string::npos,
          "90度矩形孔须保留原生孔型及交换后的两轴尺寸");
}

void maps_standard_physical_graphic_layers() {
  const auto convert_layer = [](std::string_view layer) {
    const std::string geometry = layer == "ComponentBodyLayer"
        ? "<Circle2D><ID>segment</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
        : "<LineSegment2D><ID>segment</ID><StartPoint><X>0</X><Y>0</Y></StartPoint>"
          "<EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>";
    const auto source = xml_root(geometry +
        "<FootprintLine><ID>line</ID><Layer>" + std::string(layer) +
        "</Layer><LineWidth>0.1</LineWidth><Shape>segment</Shape></FootprintLine>"
        "<Footprint><ID>fp</ID><Name>layer-map</Name><Shapes>line</Shapes></Footprint>");
    return disa_converter::run_conversion({.input_name = "layer-map.dfoo",
                                           .input_format = "disa-xml-dfoo",
                                           .source_bytes = source.size()},
                                          source);
  };

  for (const auto& [disa_layer, gftp_layer] : {
           std::pair{std::string_view("TopLayer"), std::string_view("TopLayer")},
           std::pair{std::string_view("BottomLayer"), std::string_view("BottomLayer")},
           std::pair{std::string_view("TopSolderMaskLayer"), std::string_view("TopSolderMaskLayer")},
           std::pair{std::string_view("BottomSolderMaskLayer"), std::string_view("BottomSolderMaskLayer")},
           std::pair{std::string_view("TopPasteMaskLayer"), std::string_view("TopPasteMaskLayer")},
           std::pair{std::string_view("BottomPasteMaskLayer"), std::string_view("BottomPasteMaskLayer")},
           std::pair{std::string_view("InnerLayer"), std::string_view("InnerLayer")},
           std::pair{std::string_view("BoardOutlineLayer"), std::string_view("BoardOutlineLayer")},
       }) {
    const auto result = convert_layer(disa_layer);
    require(result.ok && result.artifacts.size() == 1U,
            "Standard DFOO physical graphic layer must convert: " + std::string(disa_layer));
    require(result.artifacts.front().content.find("(layer \"" + std::string(gftp_layer) + "\")") !=
                std::string::npos,
            "GFTP must preserve the physical graphic layer name: " + std::string(gftp_layer));
  }

  const auto component_body = convert_layer("ComponentBodyLayer");
  require(component_body.ok && component_body.artifacts.front().content.find("\"ComponentBodyLayer\"") !=
                                   std::string::npos,
          "Native DFOO graphic layers must be preserved.");
}

void blocks_mixed_batches_atomically() {
  const std::string arbitrary = "<customer:anything xmlns:customer=\"urn:customer\"><unknown/></customer:anything>";
  for (const auto& [format, file_name, known] : {
           std::tuple{std::string("disa-xml-dsym"), std::string("known.dsym"),
                      fixture("cpp/tests/fixtures/standard-symbol.dsym")},
           std::tuple{std::string("disa-xml-dfoo"), std::string("known.dfoo"), fixture("cpp/tests/fixtures/standard-smd.dfoo")},
       }) {
    const auto result = disa_converter::run_conversion({
        .input_format = format,
        .batch_files = {{file_name, known}, {"incomplete.xml", arbitrary}},
        .input_directory_name = "batch",
        .source_bytes = known.size() + arbitrary.size(),
    }, {});
    require_blocked(result, "XML_NAMESPACE_MISMATCH");
  }
}

void merges_dsym_batch_and_splits_dfoo_batch() {
  const auto dsym = fixture("cpp/tests/fixtures/standard-symbol.dsym");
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

  const auto dfoo = fixture("cpp/tests/fixtures/standard-smd.dfoo");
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

  const auto dfoo = fixture("cpp/tests/fixtures/standard-smd.dfoo");
  const auto mismatch = disa_converter::run_conversion({
      .input_name = "BUSPCI.xml.dfoo",
      .input_format = "disa-xml-dsym",
      .output_format = "gsch-symbol-lib",
      .source_bytes = dfoo.size(),
  }, dfoo);
  require_blocked(mismatch, "MISSING_ACTIVE_ROOT");
}

void keeps_stdout_small() {
  const auto source = fixture("cpp/tests/fixtures/standard-symbol.dsym");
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
      "<Footprint><ID>f1</ID><Name>minimal</Name></Footprint></root>";
  const auto result = disa_converter::run_conversion({
      .input_name = "minimal.XML.DFOO",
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
  const auto result = disa_converter::run_conversion({.input_name = "large.json", .source_bytes = source.size(),
                                                       .max_bytes = 5U * 1024U * 1024U}, source);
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
    projects_ellipses_and_blocks_static_attributes();
    validates_only_declared_symbol_references();
    blocks_arbitrary_xml();
    blocks_unknown_or_invalid_active_semantics();
    converts_extended_dfoo_with_rectangular_hole();
    maps_standard_physical_graphic_layers();
    blocks_mixed_batches_atomically();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
