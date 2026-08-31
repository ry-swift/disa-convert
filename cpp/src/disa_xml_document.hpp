#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace disa_converter::detail {

struct DisaXmlAttribute {
  std::string name;
  std::string value;
  std::string node_path;
};

struct DisaXmlNode {
  std::string name;
  std::string text;
  std::string path;
  std::vector<DisaXmlAttribute> attributes;
  std::vector<std::size_t> children;
};

struct DisaXmlObject {
  std::string type;
  std::optional<std::string> id;
  std::size_t node_index = 0;
};

struct DisaXmlDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct DisaXmlPoint {
  double x = 0.0;
  double y = 0.0;
};

struct DisaXmlDocument {
  std::vector<DisaXmlNode> nodes;
  std::size_t root_index = 0;
  std::vector<DisaXmlObject> objects;
  std::unordered_map<std::string, std::size_t> id_index;
  std::vector<DisaXmlDiagnostic> diagnostics;
};

DisaXmlDocument parse_disa_xml_document(std::string_view source, std::size_t max_bytes,
                                        std::string_view expected_namespace);
std::vector<std::size_t> disa_xml_children(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name);
std::vector<const DisaXmlObject*> disa_xml_objects(const DisaXmlDocument& document, std::string_view type);
std::optional<std::string> disa_xml_text(const DisaXmlDocument& document, std::size_t parent,
                                         std::string_view name);
std::optional<double> disa_xml_number(const DisaXmlDocument& document, std::size_t parent,
                                      std::string_view name);
std::optional<bool> disa_xml_bool(const DisaXmlDocument& document, std::size_t parent, std::string_view name);
std::optional<DisaXmlPoint> disa_xml_point(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name);
std::vector<std::string> disa_xml_unmapped_leaf_paths(const DisaXmlDocument& document, std::size_t object_node,
                                                      const std::unordered_set<std::string>& consumed_paths);

}  // namespace disa_converter::detail
