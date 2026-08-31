#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter::detail {

enum class DisaXmlNodeType { Document, Declaration, Element, Text, CData, Comment };
enum class DisaXmlEncoding { Utf8, Utf16Le, Utf16Be };

struct DisaXmlLimits {
  std::size_t max_bytes = 5U * 1024U * 1024U;
  std::size_t max_depth = 128U;
  std::size_t max_nodes = 1000000U;
  std::size_t max_attributes = 1000000U;
};

struct DisaXmlAttribute {
  std::string name;
  std::string value;
};

struct DisaXmlNode {
  DisaXmlNodeType type = DisaXmlNodeType::Document;
  std::string name;
  std::string text;
  std::string path;
  std::vector<DisaXmlAttribute> attributes;
  std::vector<std::size_t> children;
};

struct DisaXmlDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string path;
};

struct DisaXmlDocument {
  DisaXmlEncoding encoding = DisaXmlEncoding::Utf8;
  std::vector<DisaXmlNode> nodes;
  std::optional<std::size_t> root_index;
  std::vector<DisaXmlDiagnostic> diagnostics;
};

DisaXmlDocument parse_disa_xml_document(std::string_view source, const DisaXmlLimits& limits = {});
std::string serialize_disa_xml_document(const DisaXmlDocument& document);
bool disa_xml_canonical_equal(const DisaXmlDocument& left, const DisaXmlDocument& right);
void rebuild_disa_xml_paths(DisaXmlDocument& document);

std::vector<std::size_t> disa_xml_children(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name);
std::optional<std::string> disa_xml_text(const DisaXmlDocument& document, std::size_t parent,
                                         std::string_view name);
std::optional<double> disa_xml_number(const DisaXmlDocument& document, std::size_t parent,
                                      std::string_view name);
std::optional<bool> disa_xml_bool(const DisaXmlDocument& document, std::size_t parent, std::string_view name);

}  // namespace disa_converter::detail
