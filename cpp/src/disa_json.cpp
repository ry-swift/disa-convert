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

std::string strip_json_comments(std::string_view source) {
  std::string out;
  bool in_string = false;
  bool escaped = false;
  for (std::size_t index = 0; index < source.size(); ++index) {
    const char ch = source[index];
    const char next = index + 1U < source.size() ? source[index + 1U] : '\0';
    if (in_string) {
      out.push_back(ch);
      if (escaped) escaped = false;
      else if (ch == '\\') escaped = true;
      else if (ch == '"') in_string = false;
      continue;
    }
    if (ch == '"') {
      in_string = true;
      out.push_back(ch);
    } else if (ch == '/' && next == '/') {
      while (index + 1U < source.size() && source[index + 1U] != '\n') ++index;
    } else if (ch == '/' && next == '*') {
      index += 2U;
      while (index + 1U < source.size() && !(source[index] == '*' && source[index + 1U] == '/')) ++index;
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

std::vector<std::string> object_blocks_in_array(std::string_view source, std::string_view key) {
  std::vector<std::string> blocks;
  const auto key_pos = source.find("\"" + std::string(key) + "\"");
  if (key_pos == std::string_view::npos) return blocks;
  const auto array_start = source.find('[', key_pos);
  if (array_start == std::string_view::npos) return blocks;
  bool in_string = false;
  bool escaped = false;
  int depth = 0;
  std::size_t block_start = std::string_view::npos;
  for (std::size_t index = array_start + 1U; index < source.size(); ++index) {
    const char ch = source[index];
    if (in_string) {
      if (escaped) escaped = false;
      else if (ch == '\\') escaped = true;
      else if (ch == '"') in_string = false;
      continue;
    }
    if (ch == '"') in_string = true;
    else if (ch == '{') {
      if (depth == 0) block_start = index;
      ++depth;
    } else if (ch == '}') {
      --depth;
      if (depth == 0 && block_start != std::string_view::npos) {
        blocks.emplace_back(source.substr(block_start, index - block_start + 1U));
      }
    } else if (ch == ']' && depth == 0) {
      break;
    }
  }
  return blocks;
}

std::optional<std::string> string_field(std::string_view object, std::string_view key) {
  const auto key_pos = object.find("\"" + std::string(key) + "\"");
  if (key_pos == std::string_view::npos) return std::nullopt;
  const auto colon = object.find(':', key_pos);
  const auto quote = object.find('"', colon == std::string_view::npos ? key_pos : colon);
  if (quote == std::string_view::npos) return std::nullopt;
  std::string value;
  bool escaped = false;
  for (std::size_t index = quote + 1U; index < object.size(); ++index) {
    const char ch = object[index];
    if (escaped) {
      value.push_back(ch);
      escaped = false;
    } else if (ch == '\\') {
      escaped = true;
    } else if (ch == '"') {
      return value;
    } else {
      value.push_back(ch);
    }
  }
  return std::nullopt;
}

std::optional<double> number_field(std::string_view object, std::string_view key) {
  const auto key_pos = object.find("\"" + std::string(key) + "\"");
  if (key_pos == std::string_view::npos) return std::nullopt;
  const auto colon = object.find(':', key_pos);
  if (colon == std::string_view::npos) return std::nullopt;
  std::size_t end = colon + 1U;
  while (end < object.size() && std::string_view(" \n\r\t").find(object[end]) != std::string_view::npos) ++end;
  const std::size_t start = end;
  while (end < object.size() && std::string_view("-+0123456789.eE").find(object[end]) != std::string_view::npos) ++end;
  try {
    return std::stod(std::string(object.substr(start, end - start)));
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<bool> bool_field(std::string_view object, std::string_view key) {
  const auto key_pos = object.find("\"" + std::string(key) + "\"");
  if (key_pos == std::string_view::npos) return std::nullopt;
  const auto colon = object.find(':', key_pos);
  if (colon == std::string_view::npos) return std::nullopt;
  const auto rest = object.substr(colon + 1U);
  std::size_t start = 0;
  while (start < rest.size() && std::string_view(" \n\r\t").find(rest[start]) != std::string_view::npos) ++start;
  if (rest.substr(start, 4U) == "true") return true;
  if (rest.substr(start, 5U) == "false") return false;
  return std::nullopt;
}

std::string json_escape(std::string_view value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '\\') out += "\\\\";
    else if (ch == '"') out += "\\\"";
    else if (ch == '\n') out += "\\n";
    else out.push_back(ch);
  }
  return out;
}

std::string ind(int level, int space) {
  return space <= 0 ? "" : std::string(static_cast<std::size_t>(level * space), ' ');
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

DisaSymbolPackage parse_disa_symbol_package_json(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-json-dsym"};
  if (source.size() > kMaxDisaBytes) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM exceeds max input size."));
    return package;
  }
  const auto normalized = strip_json_comments(source);
  const auto symbols = object_blocks_in_array(normalized, "Symbol");
  if (symbols.empty()) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM is missing Symbol array.", "$.Symbol"));
    return package;
  }

  std::unordered_map<std::string, std::string> attribute_values;
  for (const auto& attribute : object_blocks_in_array(normalized, "SymbolAttribute")) {
    const auto id = string_field(attribute, "ID");
    const auto value = string_field(attribute, "Value");
    if (id && value) attribute_values[*id] = *value;
  }

  const auto pin_blocks = object_blocks_in_array(normalized, "Pin");
  std::vector<DisaPinRecord> pins;
  for (std::size_t index = 0; index < pin_blocks.size(); ++index) {
    const auto& pin_block = pin_blocks[index];
    DisaPinRecord pin;
    pin.id = string_field(pin_block, "ID").value_or("pin");
    pin.electrical_type = string_field(pin_block, "ElectricalType").value_or("Power");
    pin.length = number_field(pin_block, "PinLength").value_or(0.0);
    pin.visible = bool_field(pin_block, "PinVisible").value_or(true);
    pin.at.x = number_field(pin_block, "X").value_or(0.0);
    pin.at.y = number_field(pin_block, "Y").value_or(0.0);
    pin.at.rotation = number_field(pin_block, "Rotation").value_or(0.0) * 180.0 / 3.14159265358979323846;
    pin.name = attribute_value(attribute_values, string_field(pin_block, "PinName"), package,
                               "$.Pin[" + std::to_string(index) + "].PinName");
    pin.number = attribute_value(attribute_values, string_field(pin_block, "PinNumber"), package,
                                 "$.Pin[" + std::to_string(index) + "].PinNumber");
    pins.push_back(std::move(pin));
  }

  for (const auto& symbol_block : symbols) {
    DisaSymbolRecord symbol;
    symbol.id = string_field(symbol_block, "ID").value_or("symbol");
    symbol.name = string_field(symbol_block, "Name").value_or(symbol.id);
    symbol.pins = pins;
    package.symbols.push_back(std::move(symbol));
  }
  return package;
}

std::string serialize_disa_symbol_package_json(const SymbolIR& symbol, int space, bool trailing_newline) {
  std::vector<const PinIR*> pins;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) pins.push_back(&pin);
  }
  const bool has_pins = !pins.empty();
  std::ostringstream out;
  const auto nl = space > 0 ? "\n" : "";
  const auto sep = space > 0 ? " " : "";
  out << "{" << nl;
  out << ind(1, space) << "\"Symbol\":" << sep << "[{" << nl;
  out << ind(2, space) << "\"ID\":" << sep << "\"s1\"," << nl;
  out << ind(2, space) << "\"IsHomogeneous\":" << sep << "false," << nl;
  out << ind(2, space) << "\"Name\":" << sep << "\"" << json_escape(symbol.name) << "\"," << nl;
  out << ind(2, space) << "\"Purpose\":" << sep << "\"Component\"," << nl;
  out << ind(2, space) << "\"SubPart\":" << sep << "[{\"Name\":\"1\",\"Shapes\":[";
  if (has_pins) {
    for (std::size_t index = 0; index < pins.size(); ++index) {
      if (index != 0) out << ',';
      out << "\"p" << index + 1U << "\"";
    }
  }
  out << "]}]," << nl;
  out << ind(2, space) << "\"Tolerance\":" << sep << "[{\"IsZero\":true,\"LimitsValue\":1e-8,\"ToleranceType\":\"DistanceTolerance\"}]" << nl;
  out << ind(1, space) << "}]," << nl;
  out << ind(1, space) << "\"SymbolAttribute\":" << sep << "[";
  if (has_pins) {
    for (std::size_t index = 0; index < pins.size(); ++index) {
      const auto& pin = *pins[index];
      if (index != 0) out << ',';
      out << "{\"ID\":\"a" << index * 2U + 1U << "\",\"Key\":\"Pin Name\",\"Value\":\""
          << json_escape(pin.name.value_or("")) << "\",\"ValueVisible\":true},"
          << "{\"ID\":\"a" << index * 2U + 2U << "\",\"Key\":\"Pin Number\",\"Value\":\""
          << json_escape(pin.number.value_or("")) << "\",\"ValueVisible\":true}";
    }
  }
  out << "]," << nl;
  out << ind(1, space) << "\"Pin\":" << sep << "[";
  if (has_pins) {
    for (std::size_t index = 0; index < pins.size(); ++index) {
      const auto& pin = *pins[index];
      if (index != 0) out << ',';
      out << "{\"ID\":\"p" << index + 1U << "\",\"Attribute\":[],\"Depth\":" << index + 1U
          << ",\"ElectricalType\":\"" << disa_electrical_type(pin.electrical_type) << "\",\"Location\":{\"X\":"
          << (pin.at ? format_s_expr_decimal(pin.at->x) : "0") << ",\"Y\":"
          << (pin.at ? format_s_expr_decimal(pin.at->y) : "0") << "},\"PinColor\":\"880000FF\",\"PinLength\":"
          << format_s_expr_decimal(pin.length.value_or(0.0)) << ",\"PinName\":\"a" << index * 2U + 1U
          << "\",\"PinNumber\":\"a" << index * 2U + 2U << "\",\"PinVisible\":"
          << (pin.hidden == true ? "false" : "true") << ",\"Rotation\":"
          << (pin.at ? format_s_expr_decimal(pin.at->rotation * 3.14159265358979323846 / 180.0) : "0") << "}";
    }
  }
  out << "]" << nl;
  out << "}";
  if (trailing_newline) out << '\n';
  return out.str();
}

}  // namespace kicad_interop
