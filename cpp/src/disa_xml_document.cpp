#include "disa_xml_document.hpp"

#include <pugixml.hpp>

#include <exception>
#include <string>
#include <unordered_map>
#include <utility>

namespace disa_converter::detail {
namespace {

DisaXmlDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

bool is_space(char ch) { return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t'; }

bool has_unsafe_xml_construct(std::string_view source) {
  std::string without_comments;
  std::size_t cursor = 0;
  while (cursor < source.size()) {
    const auto start = source.find("<!--", cursor);
    if (start == std::string_view::npos) {
      without_comments.append(source.substr(cursor));
      break;
    }
    without_comments.append(source.substr(cursor, start - cursor));
    const auto end = source.find("-->", start + 4U);
    if (end == std::string_view::npos) return true;
    cursor = end + 3U;
  }
  std::string_view view(without_comments);
  while (!view.empty() && is_space(view.front())) view.remove_prefix(1U);
  if (view.substr(0, 5U) == "<?xml") {
    const auto end = view.find("?>");
    if (end == std::string_view::npos) return true;
    view.remove_prefix(end + 2U);
  }
  return view.find("<?") != std::string_view::npos || view.find("<!") != std::string_view::npos;
}

std::size_t append_node(DisaXmlDocument& result, pugi::xml_node source, std::string path) {
  const auto index = result.nodes.size();
  DisaXmlNode node{.name = source.name(), .text = source.child_value(), .path = std::move(path)};
  for (const auto attribute : source.attributes()) {
    node.attributes.push_back({.name = attribute.name(), .value = attribute.value(), .node_path = node.path});
  }
  result.nodes.push_back(std::move(node));

  std::unordered_map<std::string, std::size_t> sibling_counts;
  for (const auto child : source.children()) {
    if (child.type() != pugi::node_element) continue;
    const std::string name = child.name();
    const auto ordinal = sibling_counts[name]++;
    const auto child_index = append_node(result, child, result.nodes[index].path + "." + name + "[" +
                                                           std::to_string(ordinal) + "]");
    result.nodes[index].children.push_back(child_index);
  }
  return index;
}

std::optional<std::size_t> first_child(const DisaXmlDocument& document, std::size_t parent,
                                       std::string_view name) {
  if (parent >= document.nodes.size()) return std::nullopt;
  for (const auto index : document.nodes[parent].children) {
    if (document.nodes[index].name == name) return index;
  }
  return std::nullopt;
}

void collect_leaf_paths(const DisaXmlDocument& document, std::size_t node_index, std::string_view object_path,
                        const std::unordered_set<std::string>& consumed_paths, std::vector<std::string>& result) {
  const auto& node = document.nodes[node_index];
  if (node.children.empty()) {
    const auto relative = node.path.substr(object_path.size() + 1U);
    if (!consumed_paths.contains(relative)) result.push_back(relative);
    return;
  }
  for (const auto child : node.children) collect_leaf_paths(document, child, object_path, consumed_paths, result);
}

}  // namespace

DisaXmlDocument parse_disa_xml_document(std::string_view source, std::size_t max_bytes,
                                        std::string_view expected_namespace) {
  DisaXmlDocument result;
  if (source.size() > max_bytes || has_unsafe_xml_construct(source)) {
    result.diagnostics.push_back(
        blocking("XML_UNSAFE_CONSTRUCT", "DISA XML contains an unsafe construct or exceeds the size limit."));
    return result;
  }

  pugi::xml_document document;
  const auto parsed = document.load_buffer(source.data(), source.size(), pugi::parse_default);
  if (!parsed) {
    result.diagnostics.push_back(
        blocking("XML_MALFORMED", std::string("DISA XML parse failed: ") + parsed.description()));
    return result;
  }
  const auto root = document.child("root");
  if (!root || std::string_view(root.attribute("xmlns").value()) != expected_namespace) {
    result.diagnostics.push_back(blocking("XML_NAMESPACE_MISMATCH", "DISA XML namespace does not match."));
    return result;
  }

  result.root_index = append_node(result, root, "$");
  for (const auto node_index : result.nodes[result.root_index].children) {
    const auto id = disa_xml_text(result, node_index, "ID");
    result.objects.push_back({.type = result.nodes[node_index].name, .id = id, .node_index = node_index});
    if (!id || id->empty()) continue;
    const auto [found, inserted] = result.id_index.emplace(*id, node_index);
    if (!inserted) {
      (void)found;
      result.diagnostics.push_back(blocking("DUPLICATE_DISA_ID", "Duplicate DISA object ID: " + *id,
                                            result.nodes[node_index].path + ".ID[0]"));
    }
  }
  return result;
}

std::vector<std::size_t> disa_xml_children(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name) {
  std::vector<std::size_t> result;
  if (parent >= document.nodes.size()) return result;
  for (const auto child : document.nodes[parent].children) {
    if (document.nodes[child].name == name) result.push_back(child);
  }
  return result;
}

std::vector<const DisaXmlObject*> disa_xml_objects(const DisaXmlDocument& document, std::string_view type) {
  std::vector<const DisaXmlObject*> result;
  for (const auto& object : document.objects) {
    if (object.type == type) result.push_back(&object);
  }
  return result;
}

std::optional<std::string> disa_xml_text(const DisaXmlDocument& document, std::size_t parent,
                                         std::string_view name) {
  const auto child = first_child(document, parent, name);
  return child ? std::optional<std::string>(document.nodes[*child].text) : std::nullopt;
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

std::optional<DisaXmlPoint> disa_xml_point(const DisaXmlDocument& document, std::size_t parent,
                                           std::string_view name) {
  const auto child = first_child(document, parent, name);
  if (!child) return std::nullopt;
  const auto x = disa_xml_number(document, *child, "X");
  const auto y = disa_xml_number(document, *child, "Y");
  if (!x || !y) return std::nullopt;
  return DisaXmlPoint{.x = *x, .y = *y};
}

std::vector<std::string> disa_xml_unmapped_leaf_paths(const DisaXmlDocument& document, std::size_t object_node,
                                                      const std::unordered_set<std::string>& consumed_paths) {
  std::vector<std::string> result;
  if (object_node >= document.nodes.size()) return result;
  for (const auto child : document.nodes[object_node].children) {
    collect_leaf_paths(document, child, document.nodes[object_node].path, consumed_paths, result);
  }
  return result;
}

}  // namespace disa_converter::detail
