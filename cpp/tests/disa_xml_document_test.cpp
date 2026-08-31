#include "../src/disa_xml_document.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

constexpr std::string_view kNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

bool has_diagnostic(const disa_converter::detail::DisaXmlDocument& document, std::string_view code) {
  for (const auto& diagnostic : document.diagnostics) {
    if (diagnostic.code == code) return true;
  }
  return false;
}

void preserves_complete_tree_and_object_index() {
  const std::string source =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\" version=\"1\">"
      "<Symbol custom=\"yes\"><ID>sym</ID><Curve><X>1</X></Curve><Curve><X>2</X></Curve>"
      "<Value>shape</Value></Symbol><Rectangle><ID>shape</ID></Rectangle>"
      "<Future kind=\"extension\"><Nested flag=\"true\"><Text>shape</Text></Nested></Future></root>";
  const auto document = disa_converter::detail::parse_disa_xml_document(source, source.size(), kNamespace);

  require(document.diagnostics.empty(), "Valid XML must not produce diagnostics.");
  require(document.root_index == 0U && document.nodes.size() == 13U, "Expected one complete flat node table.");
  require(document.nodes[0].path == "$" && document.nodes[0].attributes.size() == 2U,
          "Root path and all attributes must be preserved.");
  require(document.nodes[1].path == "$.Symbol[0]" && document.nodes[3].path == "$.Symbol[0].Curve[0]" &&
              document.nodes[5].path == "$.Symbol[0].Curve[1]" &&
              document.nodes[12].path == "$.Future[0].Nested[0].Text[0]",
          "Element paths must preserve hierarchy and same-name sibling order.");
  require(document.nodes[1].children == std::vector<std::size_t>({2U, 3U, 5U, 7U}),
          "Child indices must preserve source order.");
  require(document.nodes[4].text == "1" && document.nodes[6].text == "2" && document.nodes[7].text == "shape",
          "Leaf text must be preserved exactly.");
  require(document.objects.size() == 3U && document.objects[0].type == "Symbol" &&
              document.objects[0].id == "sym" && document.objects[1].id == "shape" &&
              !document.objects[2].id.has_value(),
          "Every root child must be retained as an object with an optional ID.");
  require(document.id_index.at("sym") == 1U && document.id_index.at("shape") == 8U &&
              document.id_index.size() == 2U,
          "Only non-empty ID fields may enter the index; ordinary matching text is not a reference.");
}

void blocks_duplicate_ids_and_unsafe_xml() {
  const std::string duplicate =
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Symbol><ID>same</ID></Symbol><Rectangle><ID>same</ID></Rectangle></root>";
  const auto duplicate_document =
      disa_converter::detail::parse_disa_xml_document(duplicate, duplicate.size(), kNamespace);
  require(has_diagnostic(duplicate_document, "DUPLICATE_DISA_ID"), "Duplicate non-empty IDs must block.");
  require(duplicate_document.id_index.at("same") == 1U, "Duplicate IDs must not overwrite the first object.");

  const std::string unsafe =
      "<!DOCTYPE root [<!ENTITY x SYSTEM \"file:///etc/passwd\">]>"
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"/>";
  require(has_diagnostic(disa_converter::detail::parse_disa_xml_document(unsafe, unsafe.size(), kNamespace),
                         "XML_UNSAFE_CONSTRUCT"),
          "DOCTYPE and entity declarations must be rejected before parsing.");

  const std::string bad_namespace = "<root xmlns=\"wrong\"/>";
  require(has_diagnostic(
              disa_converter::detail::parse_disa_xml_document(bad_namespace, bad_namespace.size(), kNamespace),
              "XML_NAMESPACE_MISMATCH"),
          "Unexpected namespaces must be rejected.");
}

}  // namespace

int main() {
  try {
    preserves_complete_tree_and_object_index();
    blocks_duplicate_ids_and_unsafe_xml();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
