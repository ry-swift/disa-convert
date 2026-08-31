#include "disa_xml_payload.hpp"

#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <iomanip>
#include <map>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>

namespace disa_converter::detail {
namespace {

constexpr std::string_view kPayloadBase = "__disa_converter_ast_";
constexpr std::string_view kPayloadPrefix = "__disa_converter_ast_v1__";
constexpr std::size_t kChunkBytes = 32768U;
constexpr std::size_t kMaxChunks = 512U;
constexpr std::size_t kMaxGroups = 4096U;

SExprNode atom(std::string value, SExprAtomType type = SExprAtomType::Symbol) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = type;
  node.value = std::move(value);
  return node;
}

SExprNode symbol(std::string value) { return atom(std::move(value)); }
SExprNode quoted(std::string value) { return atom(std::move(value), SExprAtomType::String); }
SExprNode number(std::size_t value) { return atom(std::to_string(value), SExprAtomType::Number); }

SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}

std::string kind_name(DisaXmlDocumentKind kind) { return kind == DisaXmlDocumentKind::Dsym ? "dsym" : "dfoo"; }

DisaXmlDocumentKind parse_kind(std::string_view value) {
  if (value == "dsym") return DisaXmlDocumentKind::Dsym;
  if (value == "dfoo") return DisaXmlDocumentKind::Dfoo;
  throw DisaXmlPayloadError("Payload kind is invalid.");
}

std::string encoding_name(DisaXmlEncoding encoding) {
  if (encoding == DisaXmlEncoding::Utf8) return "utf8";
  return encoding == DisaXmlEncoding::Utf16Le ? "utf16le" : "utf16be";
}

DisaXmlEncoding parse_encoding(std::string_view value) {
  if (value == "utf8") return DisaXmlEncoding::Utf8;
  if (value == "utf16le") return DisaXmlEncoding::Utf16Le;
  if (value == "utf16be") return DisaXmlEncoding::Utf16Be;
  throw DisaXmlPayloadError("Payload encoding is invalid.");
}

std::string type_name(DisaXmlNodeType type) {
  switch (type) {
    case DisaXmlNodeType::Document: return "document";
    case DisaXmlNodeType::Declaration: return "declaration";
    case DisaXmlNodeType::Element: return "element";
    case DisaXmlNodeType::Text: return "text";
    case DisaXmlNodeType::CData: return "cdata";
    case DisaXmlNodeType::Comment: return "comment";
  }
  throw DisaXmlPayloadError("Payload node type is invalid.");
}

DisaXmlNodeType parse_type(std::string_view value) {
  if (value == "document") return DisaXmlNodeType::Document;
  if (value == "declaration") return DisaXmlNodeType::Declaration;
  if (value == "element") return DisaXmlNodeType::Element;
  if (value == "text") return DisaXmlNodeType::Text;
  if (value == "cdata") return DisaXmlNodeType::CData;
  if (value == "comment") return DisaXmlNodeType::Comment;
  throw DisaXmlPayloadError("Payload node type is invalid.");
}

SExprNode encode_node(const DisaXmlNode& source) {
  std::vector<SExprNode> attributes{symbol("attributes")};
  for (const auto& attribute : source.attributes)
    attributes.push_back(list({symbol("attribute"), quoted(attribute.name), quoted(attribute.value)}));
  std::vector<SExprNode> children{symbol("children")};
  for (const auto child : source.children) children.push_back(number(child));
  return list({symbol("node"), symbol(type_name(source.type)), quoted(source.name), quoted(source.text),
               list(std::move(attributes)), list(std::move(children))});
}

bool is_head(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items[0].is_atom() &&
         node.items[0].atom_type == SExprAtomType::Symbol && node.items[0].value == head;
}

const SExprNode& exact_list(const SExprNode& node, std::string_view head, std::size_t size) {
  if (!is_head(node, head) || node.items.size() != size) throw DisaXmlPayloadError("Payload shape is invalid.");
  return node;
}

std::string_view exact_atom(const SExprNode& node, SExprAtomType type) {
  if (!node.is_atom() || node.atom_type != type) throw DisaXmlPayloadError("Payload atom type is invalid.");
  return node.value;
}

std::size_t parse_size(std::string_view value) {
  std::size_t result = 0;
  const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
  if (error != std::errc() || end != value.data() + value.size() || value.empty())
    throw DisaXmlPayloadError("Payload integer is invalid.");
  return result;
}

std::size_t exact_size_atom(const SExprNode& node) {
  return parse_size(exact_atom(node, SExprAtomType::Number));
}

std::uint64_t fnv1a(std::string_view source) {
  std::uint64_t hash = 14695981039346656037ULL;
  for (const unsigned char byte : source) {
    hash ^= byte;
    hash *= 1099511628211ULL;
  }
  return hash;
}

std::string checksum(std::string_view source) {
  std::ostringstream output;
  output << std::hex << std::nouppercase << std::setw(16) << std::setfill('0') << fnv1a(source);
  return output.str();
}

std::string group_name(std::size_t group) {
  if (group > 999999U) throw DisaXmlPayloadError("Payload group is out of range.");
  std::ostringstream output;
  output << std::setw(6) << std::setfill('0') << group;
  return output.str();
}

std::vector<std::string> split_chunks(std::string_view source) {
  std::vector<std::string> chunks;
  for (std::size_t start = 0; start < source.size();) {
    std::size_t end = std::min(start + kChunkBytes, source.size());
    while (end < source.size() && (static_cast<unsigned char>(source[end]) & 0xc0U) == 0x80U) --end;
    chunks.emplace_back(source.substr(start, end - start));
    start = end;
  }
  if (chunks.empty()) chunks.emplace_back();
  if (chunks.size() > kMaxChunks) throw DisaXmlPayloadError("Payload exceeds the chunk limit.");
  return chunks;
}

void validate_tree(DisaXmlDocument& document) {
  if (document.nodes.empty() || document.nodes.size() > 1000000U ||
      document.nodes[0].type != DisaXmlNodeType::Document || !document.root_index ||
      *document.root_index >= document.nodes.size() ||
      document.nodes[*document.root_index].type != DisaXmlNodeType::Element) {
    throw DisaXmlPayloadError("Payload document root is invalid.");
  }
  std::vector<std::size_t> parents(document.nodes.size());
  std::size_t attributes = 0U;
  std::size_t direct_elements = 0U;
  for (std::size_t index = 0; index < document.nodes.size(); ++index) {
    const auto& node = document.nodes[index];
    if ((attributes += node.attributes.size()) > 1000000U) throw DisaXmlPayloadError("Payload has too many attributes.");
    const bool container = node.type == DisaXmlNodeType::Document || node.type == DisaXmlNodeType::Element;
    const bool attributed = node.type == DisaXmlNodeType::Declaration || node.type == DisaXmlNodeType::Element;
    if ((!container && !node.children.empty()) || (!attributed && !node.attributes.empty()) ||
        (node.type == DisaXmlNodeType::Document && (index != 0U || !node.name.empty() || !node.text.empty())) ||
        ((node.type == DisaXmlNodeType::Element || node.type == DisaXmlNodeType::Declaration) && node.name.empty()) ||
        ((node.type == DisaXmlNodeType::Element || node.type == DisaXmlNodeType::Declaration) && !node.text.empty()) ||
        ((node.type == DisaXmlNodeType::Text || node.type == DisaXmlNodeType::CData ||
          node.type == DisaXmlNodeType::Comment) && !node.name.empty())) {
      throw DisaXmlPayloadError("Payload node content is invalid.");
    }
    for (const auto child : node.children) {
      if (child >= document.nodes.size() || child == 0U || ++parents[child] != 1U)
        throw DisaXmlPayloadError("Payload node graph is invalid.");
      const auto child_type = document.nodes[child].type;
      if ((node.type == DisaXmlNodeType::Element &&
           (child_type == DisaXmlNodeType::Document || child_type == DisaXmlNodeType::Declaration)) ||
          (node.type == DisaXmlNodeType::Document && child_type == DisaXmlNodeType::Document))
        throw DisaXmlPayloadError("Payload parent-child types are invalid.");
      if (index == 0U && document.nodes[child].type == DisaXmlNodeType::Element) ++direct_elements;
    }
  }
  if (parents[0] != 0U || direct_elements != 1U) throw DisaXmlPayloadError("Payload root count is invalid.");
  std::vector<std::pair<std::size_t, std::size_t>> pending{{0U, 0U}};
  std::size_t visited = 0U;
  while (!pending.empty()) {
    const auto [index, depth] = pending.back();
    pending.pop_back();
    if (++visited > document.nodes.size() || depth > 128U) throw DisaXmlPayloadError("Payload tree depth is invalid.");
    for (const auto child : document.nodes[index].children) pending.emplace_back(child, depth + 1U);
  }
  if (visited != document.nodes.size()) throw DisaXmlPayloadError("Payload contains unreachable nodes.");
  if (parents[*document.root_index] != 1U) throw DisaXmlPayloadError("Payload root parent is invalid.");
  if (std::find(document.nodes[0].children.begin(), document.nodes[0].children.end(), *document.root_index) ==
      document.nodes[0].children.end()) throw DisaXmlPayloadError("Payload root is not a direct document child.");
  rebuild_disa_xml_paths(document);
}

struct Envelope {
  std::optional<DisaXmlDocumentKind> kind;
  std::optional<std::size_t> chunk_count;
  std::optional<std::string> expected_checksum;
  std::map<std::size_t, std::string> chunks;
};

}  // namespace

std::string encode_disa_xml_ast(const DisaXmlDocument& document, DisaXmlDocumentKind kind) {
  if (!document.diagnostics.empty() || document.nodes.empty() || !document.root_index)
    throw DisaXmlPayloadError("Only a valid XML AST can be encoded.");
  std::vector<SExprNode> nodes{symbol("nodes")};
  for (const auto& node : document.nodes) nodes.push_back(encode_node(node));
  const auto root = list({symbol("disa_xml_ast"), list({symbol("version"), number(1U)}),
                          list({symbol("kind"), symbol(kind_name(kind))}),
                          list({symbol("encoding"), symbol(encoding_name(document.encoding))}),
                          list({symbol("root"), number(*document.root_index)}), list(std::move(nodes))});
  return print_s_expr_document({.expressions = {root}}, {.trailing_newline = false});
}

DisaXmlPayloadGroup decode_disa_xml_ast(std::string_view source) {
  SExprDocument parsed;
  try {
    parsed = parse_s_expr_document(source, {.max_input_bytes = kChunkBytes * kMaxChunks,
                                            .max_depth = 32U,
                                            .max_tokens = 1000000U,
                                            .max_atom_bytes = 5U * 1024U * 1024U});
  } catch (const SExprParseError& error) {
    throw DisaXmlPayloadError(std::string("Payload S-expression is invalid: ") + error.what());
  }
  if (parsed.expressions.size() != 1U) throw DisaXmlPayloadError("Payload must contain one expression.");
  const auto& root = exact_list(parsed.expressions[0], "disa_xml_ast", 6U);
  const auto& version = exact_list(root.items[1], "version", 2U);
  if (exact_size_atom(version.items[1]) != 1U) throw DisaXmlPayloadError("Payload version is unsupported.");
  const auto& kind = exact_list(root.items[2], "kind", 2U);
  const auto& encoding = exact_list(root.items[3], "encoding", 2U);
  const auto& root_index = exact_list(root.items[4], "root", 2U);
  const auto& nodes = root.items[5];
  if (!is_head(nodes, "nodes") || nodes.items.size() > 1000001U) throw DisaXmlPayloadError("Payload nodes are invalid.");

  DisaXmlPayloadGroup result;
  result.kind = parse_kind(exact_atom(kind.items[1], SExprAtomType::Symbol));
  result.document.encoding = parse_encoding(exact_atom(encoding.items[1], SExprAtomType::Symbol));
  result.document.root_index = exact_size_atom(root_index.items[1]);
  for (std::size_t index = 1U; index < nodes.items.size(); ++index) {
    const auto& row = exact_list(nodes.items[index], "node", 6U);
    DisaXmlNode node;
    node.type = parse_type(exact_atom(row.items[1], SExprAtomType::Symbol));
    node.name = std::string(exact_atom(row.items[2], SExprAtomType::String));
    node.text = std::string(exact_atom(row.items[3], SExprAtomType::String));
    if (!is_head(row.items[4], "attributes") || !is_head(row.items[5], "children"))
      throw DisaXmlPayloadError("Payload node lists are invalid.");
    for (std::size_t item = 1U; item < row.items[4].items.size(); ++item) {
      const auto& attribute = exact_list(row.items[4].items[item], "attribute", 3U);
      node.attributes.push_back({std::string(exact_atom(attribute.items[1], SExprAtomType::String)),
                                 std::string(exact_atom(attribute.items[2], SExprAtomType::String))});
    }
    for (std::size_t item = 1U; item < row.items[5].items.size(); ++item)
      node.children.push_back(exact_size_atom(row.items[5].items[item]));
    result.document.nodes.push_back(std::move(node));
  }
  validate_tree(result.document);
  return result;
}

std::vector<DisaXmlPayloadProperty> make_disa_xml_payload(const DisaXmlDocument& document,
                                                          DisaXmlDocumentKind kind, std::size_t group) {
  const auto encoded = encode_disa_xml_ast(document, kind);
  const auto chunks = split_chunks(encoded);
  const auto prefix = std::string(kPayloadPrefix) + group_name(group) + "__";
  std::vector<DisaXmlPayloadProperty> result{{prefix + "kind", kind_name(kind)},
                                             {prefix + "chunk_count", std::to_string(chunks.size())},
                                             {prefix + "checksum", checksum(encoded)}};
  for (std::size_t index = 0; index < chunks.size(); ++index)
    result.push_back({prefix + "chunk_" + group_name(index), chunks[index]});
  return result;
}

std::vector<DisaXmlPayloadGroup> extract_disa_xml_payload(
    const std::vector<DisaXmlPayloadProperty>& properties) {
  std::map<std::size_t, Envelope> envelopes;
  std::unordered_set<std::string> seen_keys;
  for (const auto& property : properties) {
    if (!property.key.starts_with(kPayloadBase)) continue;
    if (!property.key.starts_with(kPayloadPrefix)) throw DisaXmlPayloadError("Payload version is unsupported.");
    if (!seen_keys.insert(property.key).second) throw DisaXmlPayloadError("Payload property is duplicated.");
    const auto tail = std::string_view(property.key).substr(kPayloadPrefix.size());
    if (tail.size() < 9U || tail[6] != '_' || tail[7] != '_') throw DisaXmlPayloadError("Payload key is invalid.");
    const auto group = parse_size(tail.substr(0, 6U));
    if (group_name(group) != tail.substr(0, 6U)) throw DisaXmlPayloadError("Payload group is invalid.");
    auto& envelope = envelopes[group];
    if (envelopes.size() > kMaxGroups) throw DisaXmlPayloadError("Payload has too many groups.");
    const auto field = tail.substr(8U);
    if (field == "kind") {
      if (envelope.kind) throw DisaXmlPayloadError("Payload kind is duplicated.");
      envelope.kind = parse_kind(property.value);
    } else if (field == "chunk_count") {
      if (envelope.chunk_count) throw DisaXmlPayloadError("Payload chunk count is duplicated.");
      envelope.chunk_count = parse_size(property.value);
      if (*envelope.chunk_count == 0U || *envelope.chunk_count > kMaxChunks)
        throw DisaXmlPayloadError("Payload chunk count is invalid.");
    } else if (field == "checksum") {
      if (envelope.expected_checksum) throw DisaXmlPayloadError("Payload checksum is duplicated.");
      if (property.value.size() != 16U || !std::all_of(property.value.begin(), property.value.end(), [](char ch) {
            return (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f');
          })) throw DisaXmlPayloadError("Payload checksum is invalid.");
      envelope.expected_checksum = property.value;
    } else if (field.starts_with("chunk_") && field.size() == 12U) {
      if (property.value.size() > kChunkBytes) throw DisaXmlPayloadError("Payload chunk is too large.");
      const auto chunk = parse_size(field.substr(6U));
      if (group_name(chunk) != field.substr(6U) || !envelope.chunks.emplace(chunk, property.value).second)
        throw DisaXmlPayloadError("Payload chunk is duplicated or invalid.");
    } else {
      throw DisaXmlPayloadError("Payload field is invalid.");
    }
  }

  std::vector<DisaXmlPayloadGroup> result;
  for (auto& [group, envelope] : envelopes) {
    if (!envelope.kind || !envelope.chunk_count || !envelope.expected_checksum ||
        envelope.chunks.size() != *envelope.chunk_count) throw DisaXmlPayloadError("Payload metadata is incomplete.");
    std::string encoded;
    for (std::size_t index = 0; index < *envelope.chunk_count; ++index) {
      const auto found = envelope.chunks.find(index);
      if (found == envelope.chunks.end()) throw DisaXmlPayloadError("Payload chunks are not contiguous.");
      encoded += found->second;
    }
    if (checksum(encoded) != *envelope.expected_checksum) throw DisaXmlPayloadError("Payload checksum does not match.");
    auto decoded = decode_disa_xml_ast(encoded);
    if (decoded.kind != *envelope.kind) throw DisaXmlPayloadError("Payload kind does not match its envelope.");
    decoded.group = group;
    result.push_back(std::move(decoded));
  }
  return result;
}

}  // namespace disa_converter::detail
