#include "disa_symbol_common.hpp"

#include <cmath>
#include <cctype>
#include <utility>

namespace kicad_interop::detail {

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

std::string disa_electrical_type(std::string_view kicad) {
  if (kicad == "input") return "Input";
  if (kicad == "output") return "Output";
  if (kicad == "bidirectional") return "Bidirectional";
  if (kicad == "tri_state") return "ThreeState";
  if (kicad == "passive") return "Passive";
  if (kicad == "open_collector") return "OpenCollector";
  if (kicad == "open_emitter") return "OpenEmitter";
  if (kicad == "power_in" || kicad == "power_out") return "Power";
  if (kicad == "no_connect") return "Undefined";
  return "Undefined";
}

std::string disa_pin_shape(std::string_view kicad_graphic_style) {
  if (kicad_graphic_style == "inverted") return "Dot";
  return "Line";
}

std::string lower_ascii(std::string value) {
  for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

std::string disa_fill_style(const std::optional<FillStyle>& fill) {
  if (!fill || !fill->type) return "None";
  const auto type = lower_ascii(*fill->type);
  if (type == "none") return "None";
  if (type == "outline" || type == "background" || type == "solid") return "Solid";
  return *fill->type;
}

bool disa_fill_visible(const std::optional<FillStyle>& fill) {
  return disa_fill_style(fill) != "None";
}

bool disa_line_visible(const std::optional<StrokeStyle>& stroke) {
  if (stroke && stroke->visible) return *stroke->visible;
  if (stroke && stroke->width) return std::abs(*stroke->width) > 1e-12;
  return true;
}

double disa_line_width(const std::optional<StrokeStyle>& stroke) {
  if (!disa_line_visible(stroke)) return 0.0;
  return stroke && stroke->width ? *stroke->width : 0.254;
}

std::string disa_attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                                 const std::optional<std::string>& reference, DisaSymbolPackage& package,
                                 std::string path) {
  if (!reference || reference->empty()) {
    package.diagnostics.push_back(disa_blocking(
        "MISSING_OBJECT_REFERENCE", "DISA pin is missing a required attribute reference.", std::move(path)));
    return {};
  }
  const auto found = attributes.find(*reference);
  if (found == attributes.end()) {
    package.diagnostics.push_back(disa_blocking(
        "MISSING_OBJECT_REFERENCE", "DISA pin references a missing SymbolAttribute: " + *reference, std::move(path)));
    return {};
  }
  return found->second.value;
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}

}  // namespace kicad_interop::detail
