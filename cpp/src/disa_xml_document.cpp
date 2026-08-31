#include "disa_xml_document.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <exception>
#include <functional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

namespace disa_converter::detail {
namespace {

DisaXmlDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

std::string lower_ascii(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char ch) {
    return static_cast<char>(std::tolower(ch));
  });
  return value;
}

void append_utf8(std::string& out, char32_t value) {
  if (value <= 0x7fU) {
    out.push_back(static_cast<char>(value));
  } else if (value <= 0x7ffU) {
    out.push_back(static_cast<char>(0xc0U | (value >> 6U)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3fU)));
  } else if (value <= 0xffffU) {
    out.push_back(static_cast<char>(0xe0U | (value >> 12U)));
    out.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3fU)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3fU)));
  } else {
    out.push_back(static_cast<char>(0xf0U | (value >> 18U)));
    out.push_back(static_cast<char>(0x80U | ((value >> 12U) & 0x3fU)));
    out.push_back(static_cast<char>(0x80U | ((value >> 6U) & 0x3fU)));
    out.push_back(static_cast<char>(0x80U | (value & 0x3fU)));
  }
}

bool validate_utf8(std::string_view source) {
  for (std::size_t offset = 0; offset < source.size();) {
    const auto first = static_cast<unsigned char>(source[offset]);
    std::size_t length = 0;
    char32_t value = 0;
    if (first < 0x80U) {
      length = 1U;
      value = first;
    } else if ((first & 0xe0U) == 0xc0U) {
      length = 2U;
      value = first & 0x1fU;
    } else if ((first & 0xf0U) == 0xe0U) {
      length = 3U;
      value = first & 0x0fU;
    } else if ((first & 0xf8U) == 0xf0U) {
      length = 4U;
      value = first & 0x07U;
    } else {
      return false;
    }
    if (offset + length > source.size()) return false;
    for (std::size_t index = 1; index < length; ++index) {
      const auto byte = static_cast<unsigned char>(source[offset + index]);
      if ((byte & 0xc0U) != 0x80U) return false;
      value = (value << 6U) | (byte & 0x3fU);
    }
    if ((length == 2U && value < 0x80U) || (length == 3U && value < 0x800U) ||
        (length == 4U && value < 0x10000U) || (value >= 0xd800U && value <= 0xdfffU) ||
        value > 0x10ffffU) {
      return false;
    }
    offset += length;
  }
  return true;
}

bool decode_source(std::string_view raw, DisaXmlEncoding& encoding, std::string& utf8) {
  std::size_t offset = 0;
  if (raw.size() >= 3U && raw.substr(0, 3U) == "\xef\xbb\xbf") {
    encoding = DisaXmlEncoding::Utf8;
    offset = 3U;
  } else if (raw.size() >= 2U && raw.substr(0, 2U) == "\xff\xfe") {
    encoding = DisaXmlEncoding::Utf16Le;
    offset = 2U;
  } else if (raw.size() >= 2U && raw.substr(0, 2U) == "\xfe\xff") {
    encoding = DisaXmlEncoding::Utf16Be;
    offset = 2U;
  } else if (raw.size() >= 2U && raw[0] == '<' && raw[1] == '\0') {
    encoding = DisaXmlEncoding::Utf16Le;
  } else if (raw.size() >= 2U && raw[0] == '\0' && raw[1] == '<') {
    encoding = DisaXmlEncoding::Utf16Be;
  } else {
    encoding = DisaXmlEncoding::Utf8;
  }

  if (encoding == DisaXmlEncoding::Utf8) {
    const auto content = raw.substr(offset);
    if (!validate_utf8(content)) return false;
    utf8.assign(content);
    return true;
  }
  if ((raw.size() - offset) % 2U != 0U) return false;
  const bool little = encoding == DisaXmlEncoding::Utf16Le;
  auto unit_at = [&](std::size_t at) {
    const auto first = static_cast<std::uint16_t>(static_cast<unsigned char>(raw[at]));
    const auto second = static_cast<std::uint16_t>(static_cast<unsigned char>(raw[at + 1U]));
    return static_cast<std::uint16_t>(little ? first | (second << 8U) : (first << 8U) | second);
  };
  while (offset < raw.size()) {
    const auto first = unit_at(offset);
    offset += 2U;
    char32_t value = first;
    if (first >= 0xd800U && first <= 0xdbffU) {
      if (offset >= raw.size()) return false;
      const auto second = unit_at(offset);
      if (second < 0xdc00U || second > 0xdfffU) return false;
      offset += 2U;
      value = 0x10000U + ((first - 0xd800U) << 10U) + (second - 0xdc00U);
    } else if (first >= 0xdc00U && first <= 0xdfffU) {
      return false;
    }
    append_utf8(utf8, value);
  }
  return true;
}

std::optional<std::string> declaration_encoding(std::string_view source) {
  if (!source.starts_with("<?xml")) return std::nullopt;
  const auto end = source.find("?>");
  if (end == std::string_view::npos) return std::string();
  const auto header = source.substr(5U, end - 5U);
  const auto key = header.find("encoding");
  if (key == std::string_view::npos) return std::nullopt;
  std::size_t cursor = key + 8U;
  while (cursor < header.size() && std::isspace(static_cast<unsigned char>(header[cursor]))) ++cursor;
  if (cursor >= header.size() || header[cursor++] != '=') return std::string();
  while (cursor < header.size() && std::isspace(static_cast<unsigned char>(header[cursor]))) ++cursor;
  if (cursor >= header.size() || (header[cursor] != '"' && header[cursor] != '\'')) return std::string();
  const char quote = header[cursor++];
  const auto close = header.find(quote, cursor);
  return close == std::string_view::npos ? std::string() : lower_ascii(std::string(header.substr(cursor, close - cursor)));
}

bool declaration_matches(std::string_view source, DisaXmlEncoding encoding) {
  const auto declared = declaration_encoding(source);
  if (!declared) return true;
  if (encoding == DisaXmlEncoding::Utf8) return *declared == "utf-8" || *declared == "utf8";
  if (encoding == DisaXmlEncoding::Utf16Le) return *declared == "utf-16" || *declared == "utf-16le";
  return *declared == "utf-16" || *declared == "utf-16be";
}

bool has_unsafe_construct(std::string_view source) {
  for (std::size_t offset = 0; offset < source.size();) {
    if (source.substr(offset).starts_with("<!--")) {
      const auto end = source.find("-->", offset + 4U);
      if (end == std::string_view::npos) return true;
      offset = end + 3U;
    } else if (source.substr(offset).starts_with("<![CDATA[")) {
      const auto end = source.find("]]>", offset + 9U);
      if (end == std::string_view::npos) return true;
      offset = end + 3U;
    } else if (source.substr(offset).starts_with("<?")) {
      if (offset != 0U || !source.starts_with("<?xml") || source.size() <= 5U ||
          (!std::isspace(static_cast<unsigned char>(source[5])) && source[5] != '?')) return true;
      const auto end = source.find("?>", offset + 5U);
      if (end == std::string_view::npos) return true;
      offset = end + 2U;
    } else if (source.substr(offset).starts_with("<!")) {
      return true;
    } else {
      ++offset;
    }
  }
  return false;
}

DisaXmlNodeType node_type(pugi::xml_node_type type) {
  switch (type) {
    case pugi::node_declaration: return DisaXmlNodeType::Declaration;
    case pugi::node_element: return DisaXmlNodeType::Element;
    case pugi::node_pcdata: return DisaXmlNodeType::Text;
    case pugi::node_cdata: return DisaXmlNodeType::CData;
    case pugi::node_comment: return DisaXmlNodeType::Comment;
    default: return DisaXmlNodeType::Document;
  }
}

std::size_t append_node(DisaXmlDocument& result, pugi::xml_node source) {
  const auto index = result.nodes.size();
  DisaXmlNode node{.type = node_type(source.type()), .name = source.name()};
  if (node.type == DisaXmlNodeType::Text || node.type == DisaXmlNodeType::CData ||
      node.type == DisaXmlNodeType::Comment) {
    node.text = source.value();
  }
  for (const auto attribute : source.attributes()) node.attributes.push_back({attribute.name(), attribute.value()});
  result.nodes.push_back(std::move(node));
  for (const auto child : source.children()) {
    const auto child_index = append_node(result, child);
    result.nodes[index].children.push_back(child_index);
  }
  return index;
}

std::string path_token(const DisaXmlNode& node) {
  switch (node.type) {
    case DisaXmlNodeType::Declaration: return "declaration";
    case DisaXmlNodeType::Element: return node.name;
    case DisaXmlNodeType::Text: return "text";
    case DisaXmlNodeType::CData: return "cdata";
    case DisaXmlNodeType::Comment: return "comment";
    case DisaXmlNodeType::Document: return "document";
  }
  return "node";
}

void append_to_xml(pugi::xml_node parent, const DisaXmlDocument& document, std::size_t index) {
  const auto& source = document.nodes[index];
  pugi::xml_node target;
  if (source.type == DisaXmlNodeType::Element) target = parent.append_child(source.name.c_str());
  if (source.type == DisaXmlNodeType::Declaration) target = parent.append_child(pugi::node_declaration);
  if (source.type == DisaXmlNodeType::Text) target = parent.append_child(pugi::node_pcdata);
  if (source.type == DisaXmlNodeType::CData) target = parent.append_child(pugi::node_cdata);
  if (source.type == DisaXmlNodeType::Comment) target = parent.append_child(pugi::node_comment);
  if (!target) return;
  if (source.type == DisaXmlNodeType::Declaration) target.set_name(source.name.c_str());
  if (source.type == DisaXmlNodeType::Text || source.type == DisaXmlNodeType::CData ||
      source.type == DisaXmlNodeType::Comment) {
    target.set_value(source.text.c_str());
  }
  for (const auto& attribute : source.attributes)
    target.append_attribute(attribute.name.c_str()).set_value(attribute.value.c_str());
  for (const auto child : source.children) append_to_xml(target, document, child);
}

}  // namespace

DisaXmlDocument parse_disa_xml_document(std::string_view source, const DisaXmlLimits& limits) {
  DisaXmlDocument result;
  if (source.size() > limits.max_bytes) {
    result.diagnostics.push_back(blocking("XML_RESOURCE_LIMIT", "XML input exceeds the byte limit."));
    return result;
  }
  std::string utf8;
  if (!decode_source(source, result.encoding, utf8) || !declaration_matches(utf8, result.encoding)) {
    result.diagnostics.push_back(blocking("XML_ENCODING_ERROR", "XML encoding is invalid or inconsistent."));
    return result;
  }
  if (has_unsafe_construct(utf8)) {
    result.diagnostics.push_back(blocking("XML_UNSAFE_CONSTRUCT", "XML contains a prohibited construct."));
    return result;
  }

  pugi::xml_document parsed_document;
  const unsigned flags = pugi::parse_default | pugi::parse_declaration | pugi::parse_comments | pugi::parse_ws_pcdata;
  const auto parsed = parsed_document.load_buffer(utf8.data(), utf8.size(), flags, pugi::encoding_utf8);
  if (!parsed) {
    result.diagnostics.push_back(blocking("XML_MALFORMED", std::string("XML parse failed: ") + parsed.description()));
    return result;
  }

  struct Pending { pugi::xml_node node; std::size_t depth; };
  std::vector<Pending> pending;
  for (const auto child : parsed_document.children()) pending.push_back({child, 1U});
  std::size_t nodes = 1U;
  std::size_t attributes = 0U;
  std::size_t roots = 0U;
  while (!pending.empty()) {
    const auto current = pending.back();
    pending.pop_back();
    if (++nodes > limits.max_nodes || current.depth > limits.max_depth) {
      result.diagnostics.push_back(blocking("XML_RESOURCE_LIMIT", "XML node count or depth exceeds the limit."));
      return result;
    }
    if (current.node.parent() == parsed_document && current.node.type() == pugi::node_element) ++roots;
    for (const auto attribute : current.node.attributes()) {
      (void)attribute;
      if (++attributes > limits.max_attributes) {
        result.diagnostics.push_back(blocking("XML_RESOURCE_LIMIT", "XML attribute count exceeds the limit."));
        return result;
      }
    }
    for (const auto child : current.node.children()) pending.push_back({child, current.depth + 1U});
  }
  if (roots != 1U) {
    result.diagnostics.push_back(blocking("XML_MALFORMED", "XML must contain exactly one root element."));
    return result;
  }

  result.nodes.push_back({.type = DisaXmlNodeType::Document});
  for (const auto child : parsed_document.children()) {
    const auto child_index = append_node(result, child);
    result.nodes[0].children.push_back(child_index);
    if (result.nodes[child_index].type == DisaXmlNodeType::Element) result.root_index = child_index;
  }
  rebuild_disa_xml_paths(result);
  return result;
}

void rebuild_disa_xml_paths(DisaXmlDocument& document) {
  if (document.nodes.empty()) return;
  document.nodes[0].path = "$document";
  std::function<void(std::size_t)> assign_children = [&](std::size_t parent) {
    std::unordered_map<std::string, std::size_t> ordinals;
    for (const auto child : document.nodes[parent].children) {
      const auto token = path_token(document.nodes[child]);
      const auto ordinal = ordinals[token]++;
      document.nodes[child].path = child == document.root_index ? "$" :
          document.nodes[parent].path + "." + token + "[" + std::to_string(ordinal) + "]";
      assign_children(child);
    }
  };
  assign_children(0U);
}

std::string serialize_disa_xml_document(const DisaXmlDocument& document) {
  if (document.nodes.empty() || !document.root_index || !document.diagnostics.empty()) return {};
  pugi::xml_document rebuilt;
  for (const auto child : document.nodes[0].children) append_to_xml(rebuilt, document, child);
  for (auto child : rebuilt.children()) {
    if (child.type() != pugi::node_declaration) continue;
    auto encoding = child.attribute("encoding");
    if (encoding) encoding.set_value("UTF-8");
    break;
  }
  std::ostringstream output;
  rebuilt.print(output, "", pugi::format_raw, pugi::encoding_utf8);
  return output.str();
}

bool disa_xml_canonical_equal(const DisaXmlDocument& left, const DisaXmlDocument& right) {
  if (!left.diagnostics.empty() || !right.diagnostics.empty() || left.root_index != right.root_index ||
      left.nodes.size() != right.nodes.size()) return false;
  for (std::size_t index = 0; index < left.nodes.size(); ++index) {
    const auto& a = left.nodes[index];
    const auto& b = right.nodes[index];
    if (a.type != b.type || a.name != b.name || a.text != b.text || a.children != b.children ||
        a.attributes.size() != b.attributes.size()) return false;
    for (std::size_t attribute = 0; attribute < a.attributes.size(); ++attribute) {
      if (a.attributes[attribute].name != b.attributes[attribute].name) return false;
      if (a.type != DisaXmlNodeType::Declaration || a.attributes[attribute].name != "encoding") {
        if (a.attributes[attribute].value != b.attributes[attribute].value) return false;
      }
    }
  }
  return true;
}

std::vector<std::size_t> disa_xml_children(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name) {
  std::vector<std::size_t> result;
  if (parent >= document.nodes.size()) return result;
  for (const auto child : document.nodes[parent].children) {
    if (document.nodes[child].type == DisaXmlNodeType::Element && document.nodes[child].name == name)
      result.push_back(child);
  }
  return result;
}

std::optional<std::string> disa_xml_text(const DisaXmlDocument& document, std::size_t parent,
                                         std::string_view name) {
  const auto children = disa_xml_children(document, parent, name);
  if (children.empty()) return std::nullopt;
  std::string result;
  for (const auto child : document.nodes[children.front()].children) {
    if (document.nodes[child].type == DisaXmlNodeType::Text || document.nodes[child].type == DisaXmlNodeType::CData)
      result += document.nodes[child].text;
  }
  return result;
}

std::optional<double> disa_xml_number(const DisaXmlDocument& document, std::size_t parent,
                                      std::string_view name) {
  const auto text = disa_xml_text(document, parent, name);
  if (!text) return std::nullopt;
  try {
    std::size_t parsed = 0;
    const auto value = std::stod(*text, &parsed);
    return parsed == text->size() ? std::optional<double>(value) : std::nullopt;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<bool> disa_xml_bool(const DisaXmlDocument& document, std::size_t parent, std::string_view name) {
  const auto text = disa_xml_text(document, parent, name);
  if (text == "true") return true;
  if (text == "false") return false;
  return std::nullopt;
}

}  // namespace disa_converter::detail
