#include "../src/disa_xml_document.hpp"

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

using disa_converter::detail::DisaXmlDocument;
using disa_converter::detail::DisaXmlEncoding;
using disa_converter::detail::DisaXmlLimits;
using disa_converter::detail::DisaXmlNodeType;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

bool has_diagnostic(const DisaXmlDocument& document, std::string_view code) {
  for (const auto& diagnostic : document.diagnostics) {
    if (diagnostic.code == code) return true;
  }
  return false;
}

std::string encode_utf16(std::u16string_view source, bool little_endian, bool bom = true) {
  std::string result;
  if (bom) result.append(little_endian ? "\xff\xfe" : "\xfe\xff", 2U);
  for (const char16_t unit : source) {
    const auto value = static_cast<std::uint16_t>(unit);
    result.push_back(static_cast<char>(little_endian ? value & 0xffU : value >> 8U));
    result.push_back(static_cast<char>(little_endian ? value >> 8U : value & 0xffU));
  }
  return result;
}

std::string encoded(std::string_view utf8, DisaXmlEncoding encoding) {
  if (encoding == DisaXmlEncoding::Utf8) return std::string(utf8);
  std::u16string ascii;
  for (const char ch : utf8) ascii.push_back(static_cast<char16_t>(static_cast<unsigned char>(ch)));
  return encode_utf16(ascii, encoding == DisaXmlEncoding::Utf16Le);
}

void preserves_complete_ordered_ast() {
  const std::string source =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?><!--before-->"
      "<x:anything xmlns:x=\"urn:one\" z=\"2\" a=\"1\"> lead <![CDATA[<raw>&text]]><!--middle-->"
      "<empty/><x:item xmlns:x=\"urn:two\"/><x:item>tail &amp; \xE4\xB8\xAD</x:item></x:anything>";
  const auto document = disa_converter::detail::parse_disa_xml_document(source);

  require(document.diagnostics.empty(), "Arbitrary safe XML must parse without schema assumptions.");
  require(document.encoding == DisaXmlEncoding::Utf8 && document.root_index.has_value(),
          "The source encoding and single root must be recorded.");
  require(document.nodes.front().type == DisaXmlNodeType::Document,
          "The flat node table must begin with an explicit document node.");
  require(document.nodes[0].children.size() == 3U &&
              document.nodes[document.nodes[0].children[0]].type == DisaXmlNodeType::Declaration &&
              document.nodes[document.nodes[0].children[1]].type == DisaXmlNodeType::Comment,
          "Declaration, prolog comment and root order must be preserved.");
  const auto& root = document.nodes[*document.root_index];
  require(root.type == DisaXmlNodeType::Element && root.name == "x:anything", "QName must be preserved.");
  require(root.attributes.size() == 3U && root.attributes[0].name == "xmlns:x" &&
              root.attributes[1].name == "z" && root.attributes[2].name == "a",
          "Namespace declarations and attribute order must be preserved.");
  require(root.children.size() == 6U, "Mixed content count: " + std::to_string(root.children.size()));
  require(document.nodes[root.children[0]].type == DisaXmlNodeType::Text &&
              document.nodes[root.children[1]].type == DisaXmlNodeType::CData &&
              document.nodes[root.children[2]].type == DisaXmlNodeType::Comment &&
              document.nodes[root.children[3]].name == "empty" &&
              document.nodes[root.children[4]].name == "x:item" &&
              document.nodes[root.children[5]].name == "x:item" &&
              document.nodes[document.nodes[root.children[5]].children.front()].type == DisaXmlNodeType::Text,
          "Every content node, including repeated and empty elements, must survive flattening.");
  require(document.nodes[root.children[1]].text == "<raw>&text" &&
              document.nodes[root.children[2]].text == "middle",
          "CDATA and comment values must be preserved without XML escaping.");
  require(root.path == "$" && document.nodes[root.children[4]].path == "$.x:item[0]" &&
              document.nodes[root.children[5]].path == "$.x:item[1]" &&
              document.nodes[root.children[4]].attributes[0].value == "urn:two",
          "Stable paths and namespace redeclarations must survive parsing.");

  const auto restored = disa_converter::detail::serialize_disa_xml_document(document);
  const auto reparsed = disa_converter::detail::parse_disa_xml_document(restored);
  require(disa_converter::detail::disa_xml_canonical_equal(document, reparsed),
          "Rebuilt XML must be canonically AST-equivalent.");
}

void validates_encodings_before_xml_parse() {
  for (const auto encoding : {DisaXmlEncoding::Utf8, DisaXmlEncoding::Utf16Le, DisaXmlEncoding::Utf16Be}) {
    const std::string declaration = encoding == DisaXmlEncoding::Utf8 ? "UTF-8" : "UTF-16";
    const std::string safe = "<?xml version=\"1.0\" encoding=\"" + declaration + "\"?><any><v>ok</v></any>";
    const auto parsed = disa_converter::detail::parse_disa_xml_document(encoded(safe, encoding));
    require(parsed.diagnostics.empty() && parsed.encoding == encoding, "All three supported encodings must parse.");
    const auto restored = disa_converter::detail::serialize_disa_xml_document(parsed);
    const auto reparsed = disa_converter::detail::parse_disa_xml_document(restored);
    require(reparsed.encoding == DisaXmlEncoding::Utf8 &&
                disa_converter::detail::disa_xml_canonical_equal(parsed, reparsed),
            "XML reconstruction must normalize transport encoding to UTF-8 without changing AST semantics.");

    for (const auto& danger : {
             std::string("<!DOCTYPE any [<!ENTITY x SYSTEM \"file:///etc/passwd\">]><any>&x;</any>"),
             std::string("<!ENTITY x \"boom\"><any/>"), std::string("<?work run?><any/>")}) {
      require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(encoded(danger, encoding)),
                             "XML_UNSAFE_CONSTRUCT"),
              "UTF-8/16 dangerous constructs must be rejected after decoding.");
    }
  }

  auto odd = encode_utf16(u"<a/>", true);
  odd.pop_back();
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(odd), "XML_ENCODING_ERROR"),
          "Odd UTF-16 byte counts must fail strictly.");
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(encode_utf16(u"<a>\xD800</a>", true)),
                         "XML_ENCODING_ERROR"),
          "Unpaired UTF-16 surrogates must fail strictly.");
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(
                             "<?xml version=\"1.0\" encoding=\"UTF-16\"?><a/>"),
                         "XML_ENCODING_ERROR"),
          "The declaration must agree with the byte encoding.");
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document("<?xml-stylesheet?><a/>"),
                         "XML_UNSAFE_CONSTRUCT"),
          "An XML-like processing instruction must not impersonate the declaration.");
  require(disa_converter::detail::parse_disa_xml_document("\xef\xbb\xbf<a/>").encoding ==
              DisaXmlEncoding::Utf8,
          "A UTF-8 BOM must be recognized.");
  const auto bomless_le = disa_converter::detail::parse_disa_xml_document(
      encode_utf16(u"<?xml version=\"1.0\" encoding=\"UTF-16LE\"?><a/>", true, false));
  const auto bomless_be = disa_converter::detail::parse_disa_xml_document(
      encode_utf16(u"<?xml version=\"1.0\" encoding=\"UTF-16BE\"?><a/>", false, false));
  require(bomless_le.diagnostics.empty() && bomless_le.encoding == DisaXmlEncoding::Utf16Le &&
              bomless_be.diagnostics.empty() && bomless_be.encoding == DisaXmlEncoding::Utf16Be,
          "BOM-less UTF-16 must be recognized from the zero-byte pattern.");
}

void enforces_resource_and_single_root_limits() {
  DisaXmlLimits limits;
  limits.max_bytes = 64U;
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(std::string(65U, 'x'), limits),
                         "XML_RESOURCE_LIMIT"),
          "Raw bytes must be limited before decoding.");

  limits = {};
  limits.max_depth = 2U;
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document("<a><b><c/></b></a>", limits),
                         "XML_RESOURCE_LIMIT"),
          "Depth must be bounded.");
  limits = {};
  limits.max_nodes = 2U;
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document("<a><b/></a>", limits),
                         "XML_RESOURCE_LIMIT"),
          "Node count must be bounded.");
  limits = {};
  limits.max_attributes = 1U;
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document("<a x=\"1\" y=\"2\"/>", limits),
                         "XML_RESOURCE_LIMIT"),
          "Attribute count must be bounded.");
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document("<a/><b/>"), "XML_MALFORMED"),
          "A document must have exactly one root element.");
}

}  // namespace

int main() {
  try {
    preserves_complete_ordered_ast();
    validates_encodings_before_xml_parse();
    enforces_resource_and_single_root_limits();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
