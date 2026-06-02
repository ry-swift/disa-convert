#include "kicad_interop/disa.hpp"

#include <cmath>
#include <exception>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace kicad_interop {
namespace {

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;

DisaDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

bool is_space(char ch) { return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t'; }

std::string strip_xml_comments(std::string_view source, bool& ok) {
  std::string out;
  std::size_t cursor = 0;
  ok = true;
  while (cursor < source.size()) {
    const auto start = source.find("<!--", cursor);
    if (start == std::string_view::npos) {
      out.append(source.substr(cursor));
      break;
    }
    out.append(source.substr(cursor, start - cursor));
    const auto end = source.find("-->", start + 4U);
    if (end == std::string_view::npos) {
      ok = false;
      break;
    }
    cursor = end + 3U;
  }
  return out;
}

bool has_xml_namespace(std::string_view source) {
  const std::string quoted = "xmlns=\"" + std::string(kDisaSymbolPackageXmlNamespace) + "\"";
  const std::string single = "xmlns='" + std::string(kDisaSymbolPackageXmlNamespace) + "'";
  return source.find(quoted) != std::string_view::npos || source.find(single) != std::string_view::npos;
}

bool has_unsafe_xml_construct(std::string_view source) {
  bool comments_ok = true;
  const auto no_comments = strip_xml_comments(source, comments_ok);
  if (!comments_ok) return true;
  std::string_view view(no_comments);
  while (!view.empty() && is_space(view.front())) view.remove_prefix(1U);
  if (view.substr(0, 5U) == "<?xml") {
    const auto end = view.find("?>");
    if (end == std::string_view::npos) return true;
    view.remove_prefix(end + 2U);
  }
  return view.find("<?") != std::string_view::npos || view.find("<!") != std::string_view::npos;
}

bool is_open_tag_at(std::string_view source, std::size_t pos, std::string_view tag) {
  if (pos + tag.size() + 1U > source.size() || source[pos] != '<') return false;
  if (source.substr(pos + 1U, tag.size()) != tag) return false;
  const std::size_t after = pos + 1U + tag.size();
  return after < source.size() && (source[after] == '>' || source[after] == '/' || is_space(source[after]));
}

std::vector<std::string> tag_blocks(std::string_view source, std::string_view tag) {
  std::vector<std::string> blocks;
  std::size_t cursor = 0;
  const std::string close = "</" + std::string(tag) + ">";
  while (cursor < source.size()) {
    const auto open = source.find('<', cursor);
    if (open == std::string_view::npos) break;
    if (!is_open_tag_at(source, open, tag)) {
      cursor = open + 1U;
      continue;
    }
    const auto open_end = source.find('>', open);
    if (open_end == std::string_view::npos) break;
    const auto close_pos = source.find(close, open_end + 1U);
    if (close_pos == std::string_view::npos) break;
    blocks.emplace_back(source.substr(open_end + 1U, close_pos - open_end - 1U));
    cursor = close_pos + close.size();
  }
  return blocks;
}

std::optional<std::string> text_child(std::string_view block, std::string_view tag) {
  const auto children = tag_blocks(block, tag);
  if (children.empty()) return std::nullopt;
  std::string value = children.front();
  while (!value.empty() && is_space(value.front())) value.erase(value.begin());
  while (!value.empty() && is_space(value.back())) value.pop_back();
  return value;
}

std::optional<double> number_child(std::string_view block, std::string_view tag) {
  const auto value = text_child(block, tag);
  if (!value) return std::nullopt;
  try {
    return std::stod(*value);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<bool> bool_child(std::string_view block, std::string_view tag) {
  const auto value = text_child(block, tag);
  if (!value) return std::nullopt;
  if (*value == "true") return true;
  if (*value == "false") return false;
  return std::nullopt;
}

std::string xml_unescape(std::string value) {
  struct Replacement {
    const char* from;
    const char* to;
  };
  for (const Replacement replacement : {Replacement{"&quot;", "\""}, Replacement{"&apos;", "'"},
                                        Replacement{"&lt;", "<"}, Replacement{"&gt;", ">"},
                                        Replacement{"&amp;", "&"}}) {
    std::size_t pos = 0;
    while ((pos = value.find(replacement.from, pos)) != std::string::npos) {
      value.replace(pos, std::string_view(replacement.from).size(), replacement.to);
      pos += std::string_view(replacement.to).size();
    }
  }
  return value;
}

std::string xml_escape(std::string_view value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '&') out += "&amp;";
    else if (ch == '<') out += "&lt;";
    else if (ch == '>') out += "&gt;";
    else if (ch == '"') out += "&quot;";
    else if (ch == '\'') out += "&apos;";
    else out.push_back(ch);
  }
  return out;
}

std::string disa_electrical_type(std::string_view kicad) {
  if (kicad == "input") return "Input";
  if (kicad == "output") return "Output";
  if (kicad == "bidirectional") return "Bidirectional";
  if (kicad == "tri_state") return "ThreeState";
  if (kicad == "passive") return "Passive";
  if (kicad == "power_in" || kicad == "power_out") return "Power";
  return "Undefined";
}

std::string attribute_value(const std::unordered_map<std::string, std::string>& attributes,
                            const std::optional<std::string>& reference,
                            DisaSymbolPackage& package, std::string path) {
  if (!reference || reference->empty()) {
    package.diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE", "DISA pin is missing a required attribute reference.",
                                           std::move(path)));
    return {};
  }
  const auto found = attributes.find(*reference);
  if (found == attributes.end()) {
    package.diagnostics.push_back(blocking("MISSING_OBJECT_REFERENCE",
                                           "DISA pin references a missing SymbolAttribute: " + *reference,
                                           std::move(path)));
    return {};
  }
  return found->second;
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-xml-dsym"};
  if (source.size() > kMaxDisaBytes || has_unsafe_xml_construct(source)) {
    package.diagnostics.push_back(blocking("XML_UNSAFE_CONSTRUCT", "DISA XML DSYM contains unsafe or oversized XML."));
    return package;
  }
  if (!has_xml_namespace(source)) {
    package.diagnostics.push_back(blocking("XML_NAMESPACE_MISMATCH", "DISA XML DSYM namespace does not match SymbolPackage."));
    return package;
  }

  bool comments_ok = true;
  const auto normalized = strip_xml_comments(source, comments_ok);
  if (!comments_ok) {
    package.diagnostics.push_back(blocking("XML_UNSAFE_CONSTRUCT", "DISA XML DSYM contains an unterminated comment."));
    return package;
  }

  std::unordered_map<std::string, std::string> attribute_values;
  for (const auto& attribute : tag_blocks(normalized, "SymbolAttribute")) {
    const auto id = text_child(attribute, "ID");
    const auto value = text_child(attribute, "Value");
    if (id && value) attribute_values[*id] = xml_unescape(*value);
  }

  std::vector<DisaPinRecord> pins;
  const auto pin_blocks = tag_blocks(normalized, "Pin");
  for (std::size_t index = 0; index < pin_blocks.size(); ++index) {
    const auto& pin_block = pin_blocks[index];
    DisaPinRecord pin;
    pin.id = text_child(pin_block, "ID").value_or("pin");
    pin.electrical_type = text_child(pin_block, "ElectricalType").value_or("Power");
    pin.length = number_child(pin_block, "PinLength").value_or(0.0);
    pin.visible = bool_child(pin_block, "PinVisible").value_or(true);
    pin.at.x = number_child(pin_block, "X").value_or(0.0);
    pin.at.y = number_child(pin_block, "Y").value_or(0.0);
    pin.at.rotation = number_child(pin_block, "Rotation").value_or(0.0) * 180.0 / 3.14159265358979323846;
    pin.name = attribute_value(attribute_values, text_child(pin_block, "PinName"), package,
                               "$.Pin[" + std::to_string(index) + "].PinName");
    pin.number = attribute_value(attribute_values, text_child(pin_block, "PinNumber"), package,
                                 "$.Pin[" + std::to_string(index) + "].PinNumber");
    pins.push_back(std::move(pin));
  }

  for (const auto& symbol_block : tag_blocks(normalized, "Symbol")) {
    DisaSymbolRecord symbol;
    symbol.id = text_child(symbol_block, "ID").value_or("symbol");
    symbol.name = xml_unescape(text_child(symbol_block, "Name").value_or(symbol.id));
    symbol.pins = pins;
    package.symbols.push_back(std::move(symbol));
  }
  if (package.symbols.empty()) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", "DISA XML DSYM is missing Symbol records.", "$.Symbol"));
  }
  return package;
}

std::string serialize_disa_symbol_package_xml(const SymbolIR& symbol, bool trailing_newline) {
  std::vector<const PinIR*> pins;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) pins.push_back(&pin);
  }
  const bool has_pins = !pins.empty();
  std::ostringstream out;
  out << "<?xml version=\"1.0\"?>\n";
  out << "<root xmlns=\"" << kDisaSymbolPackageXmlNamespace << "\">\n";
  out << "  <Symbol>\n";
  out << "    <ID>s1</ID>\n";
  out << "    <IsHomogeneous>false</IsHomogeneous>\n";
  out << "    <Name>" << xml_escape(symbol.name) << "</Name>\n";
  out << "    <Purpose>Component</Purpose>\n";
  out << "    <SubPart>\n";
  out << "      <Name>1</Name>\n";
  if (has_pins) {
    for (std::size_t index = 0; index < pins.size(); ++index) out << "      <Shapes>p" << index + 1U << "</Shapes>\n";
  }
  out << "    </SubPart>\n";
  out << "    <Tolerance><IsZero>true</IsZero><LimitsValue>1e-8</LimitsValue>"
      << "<ToleranceType>DistanceTolerance</ToleranceType></Tolerance>\n";
  out << "  </Symbol>\n";

  if (has_pins) {
    for (std::size_t index = 0; index < pins.size(); ++index) {
      const auto& pin = *pins[index];
      out << "  <SymbolAttribute><ID>a" << index * 2U + 1U << "</ID><Key>Pin Name</Key><Value>"
          << xml_escape(pin.name.value_or("")) << "</Value><ValueVisible>true</ValueVisible></SymbolAttribute>\n";
      out << "  <SymbolAttribute><ID>a" << index * 2U + 2U << "</ID><Key>Pin Number</Key><Value>"
          << xml_escape(pin.number.value_or("")) << "</Value><ValueVisible>true</ValueVisible></SymbolAttribute>\n";
    }
    for (std::size_t index = 0; index < pins.size(); ++index) {
      const auto& pin = *pins[index];
      out << "  <Pin>\n";
      out << "    <ID>p" << index + 1U << "</ID>\n";
      out << "    <Depth>" << index + 1U << "</Depth>\n";
      out << "    <ElectricalType>" << disa_electrical_type(pin.electrical_type) << "</ElectricalType>\n";
      out << "    <Location><X>" << (pin.at ? format_s_expr_decimal(pin.at->x) : "0") << "</X><Y>"
          << (pin.at ? format_s_expr_decimal(pin.at->y) : "0") << "</Y></Location>\n";
      out << "    <PinColor>880000FF</PinColor>\n";
      out << "    <PinLength>" << format_s_expr_decimal(pin.length.value_or(0.0)) << "</PinLength>\n";
      out << "    <PinName>a" << index * 2U + 1U << "</PinName>\n";
      out << "    <PinNumber>a" << index * 2U + 2U << "</PinNumber>\n";
      out << "    <PinVisible>" << (pin.hidden == true ? "false" : "true") << "</PinVisible>\n";
      out << "    <Rotation>" << (pin.at ? format_s_expr_decimal(pin.at->rotation * 3.14159265358979323846 / 180.0) : "0")
          << "</Rotation>\n";
      out << "  </Pin>\n";
    }
  }
  out << "</root>";
  if (trailing_newline) out << '\n';
  return out.str();
}

}  // namespace kicad_interop
