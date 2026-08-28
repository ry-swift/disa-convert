#include "disa_converter/disa.hpp"

#include "disa_symbol_common.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace disa_converter {
namespace {

using Json = nlohmann::json;

// DISA JSON 按不可信外部输入处理：先做大小限制、JSON 结构校验和引用解析，再落到内部 DTO。
// 注释剥离只为兼容历史 fixture，不把 JSONC 扩展成对外承诺的输入格式。

std::string strip_json_comments(std::string_view source, bool& ok) {
  std::string out;
  bool in_string = false;
  bool escaped = false;
  ok = true;
  for (std::size_t index = 0; index < source.size(); ++index) {
    const char ch = source[index];
    const char next = index + 1U < source.size() ? source[index + 1U] : '\0';
    if (in_string) {
      out.push_back(ch);
      if (escaped)
        escaped = false;
      else if (ch == '\\')
        escaped = true;
      else if (ch == '"')
        in_string = false;
      continue;
    }
    if (ch == '"') {
      in_string = true;
      out.push_back(ch);
    } else if (ch == '/' && next == '/') {
      while (index + 1U < source.size() && source[index + 1U] != '\n') ++index;
    } else if (ch == '/' && next == '*') {
      const auto end = source.find("*/", index + 2U);
      if (end == std::string_view::npos) {
        ok = false;
        return out;
      }
      index = end + 1U;
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

const Json* object_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return nullptr;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_object() ? &*found : nullptr;
}

const Json* array_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return nullptr;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_array() ? &*found : nullptr;
}

std::optional<std::string> string_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return std::nullopt;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_string() ? std::optional<std::string>(found->get<std::string>())
                                                     : std::nullopt;
}

std::optional<double> number_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return std::nullopt;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_number() ? std::optional<double>(found->get<double>()) : std::nullopt;
}

std::optional<bool> bool_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return std::nullopt;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_boolean() ? std::optional<bool>(found->get<bool>()) : std::nullopt;
}

Point2D point_field(const Json& object, std::string_view key) {
  const auto* point = object_field(object, key);
  return point ? Point2D{.x = number_field(*point, "X").value_or(0.0), .y = number_field(*point, "Y").value_or(0.0)}
               : Point2D{};
}

std::vector<std::string> string_array_field(const Json& object, std::string_view key) {
  std::vector<std::string> values;
  if (const auto* array = array_field(object, key)) {
    for (const auto& item : *array) {
      if (item.is_string()) values.push_back(item.get<std::string>());
    }
  }
  return values;
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_json(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-json-dsym"};
  if (source.size() > detail::kMaxDisaSymbolPackageBytes) {
    package.diagnostics.push_back(detail::disa_blocking("INVALID_JSON", "DISA JSON DSYM exceeds max input size."));
    return package;
  }

  Json root;
  try {
    bool comments_ok = true;
    const auto stripped = strip_json_comments(source, comments_ok);
    if (!comments_ok) {
      package.diagnostics.push_back(
          detail::disa_blocking("INVALID_JSON", "DISA JSON DSYM contains unterminated block comment."));
      return package;
    }
    root = Json::parse(stripped);
  } catch (const std::exception& error) {
    package.diagnostics.push_back(
        detail::disa_blocking("INVALID_JSON", std::string("DISA JSON DSYM parse failed: ") + error.what()));
    return package;
  }
  if (!root.is_object()) {
    package.diagnostics.push_back(detail::disa_blocking("INVALID_JSON", "DISA JSON DSYM root must be an object."));
    return package;
  }

  const auto* symbols = array_field(root, "Symbol");
  if (!symbols || symbols->empty()) {
    package.diagnostics.push_back(
        detail::disa_blocking("INVALID_JSON", "DISA JSON DSYM is missing Symbol array.", "$.Symbol"));
    return package;
  }

  if (const auto* attributes = array_field(root, "SymbolAttribute")) {
    for (const auto& attribute : *attributes) {
      DisaSymbolAttributeRecord record{.id = string_field(attribute, "ID").value_or(""),
                                       .key = string_field(attribute, "Key").value_or(""),
                                       .value = string_field(attribute, "Value").value_or(""),
                                       .text = string_field(attribute, "Text").value_or(""),
                                       .value_visible = bool_field(attribute, "ValueVisible").value_or(true)};
      package.attributes.push_back(std::move(record));
    }
  }
  std::unordered_map<std::string, DisaSymbolAttributeRecord> attribute_values;
  for (const auto& attribute : package.attributes) {
    if (!attribute.id.empty()) attribute_values.emplace(attribute.id, attribute);
  }

  if (const auto* fonts = array_field(root, "FontDefinition")) {
    for (const auto& item : *fonts) {
      package.font_definitions.push_back({.id = string_field(item, "ID").value_or(""),
                                          .align = string_field(item, "Align").value_or(""),
                                          .font_family = string_field(item, "FontFamily").value_or(""),
                                          .italic = bool_field(item, "Italic"),
                                          .weight = number_field(item, "Weight")});
    }
  }
  if (const auto* texts = array_field(root, "Text2D")) {
    for (const auto& item : *texts) {
      package.texts.push_back({.id = string_field(item, "ID").value_or(""),
                               .font_definition = string_field(item, "FontDefinition").value_or(""),
                               .font_size = number_field(item, "FontSize"),
                               .origin = point_field(item, "OriginPoint"),
                               .rotation = number_field(item, "Rotation").value_or(0.0),
                               .text = string_field(item, "Text").value_or("")});
    }
  }
  if (const auto* texts = array_field(root, "SymbolText")) {
    for (const auto& item : *texts) {
      package.symbol_texts.push_back(
          {.id = string_field(item, "ID").value_or(""), .text = string_field(item, "Text").value_or("")});
    }
  }
  if (const auto* rectangles = array_field(root, "Rectangle")) {
    for (const auto& item : *rectangles) {
      package.rectangles.push_back({.id = string_field(item, "ID").value_or(""),
                                    .position = point_field(item, "Position"),
                                    .width = number_field(item, "Width").value_or(0.0),
                                    .height = number_field(item, "Height").value_or(0.0),
                                    .rotation = number_field(item, "Rotation").value_or(0.0)});
    }
  }
  if (const auto* lines = array_field(root, "LineSegment2D")) {
    for (const auto& item : *lines) {
      package.line_segments.push_back({.id = string_field(item, "ID").value_or(""),
                                       .start = point_field(item, "StartPoint"),
                                       .end = point_field(item, "EndPoint")});
    }
  }
  if (const auto* polycurves = array_field(root, "Polycurve2D")) {
    for (const auto& item : *polycurves) {
      package.polycurves.push_back(
          {.id = string_field(item, "ID").value_or(""), .curves = string_array_field(item, "Curve")});
    }
  }
  if (const auto* circles = array_field(root, "Circle2D")) {
    for (const auto& item : *circles) {
      package.circles.push_back({.id = string_field(item, "ID").value_or(""),
                                 .center = point_field(item, "CenterPoint"),
                                 .radius = number_field(item, "Radius").value_or(0.0)});
    }
  }
  if (const auto* arcs = array_field(root, "Arc2D")) {
    for (const auto& item : *arcs) {
      package.arcs.push_back({.id = string_field(item, "ID").value_or(""),
                              .center = point_field(item, "CenterPoint"),
                              .radius = number_field(item, "Radius").value_or(0.0),
                              .start_angle = number_field(item, "StartAngle").value_or(0.0),
                              .end_angle = number_field(item, "EndAngle").value_or(0.0)});
    }
  }
  if (const auto* shapes = array_field(root, "SymbolShape")) {
    for (const auto& item : *shapes) {
      package.symbol_shapes.push_back({.id = string_field(item, "ID").value_or(""),
                                       .shape = string_field(item, "Shape").value_or(""),
                                       .line_width = number_field(item, "LineWidth"),
                                       .line_style = string_field(item, "LineStyle"),
                                       .fill_style = string_field(item, "FillStyle"),
                                       .line_visible = bool_field(item, "LineVisible")});
    }
  }

  if (const auto* pin_array = array_field(root, "Pin")) {
    for (std::size_t index = 0; index < pin_array->size(); ++index) {
      const auto& pin_object = (*pin_array)[index];
      DisaPinRecord pin;
      pin.id = string_field(pin_object, "ID").value_or("pin");
      pin.electrical_type = string_field(pin_object, "ElectricalType").value_or("Power");
      pin.length = number_field(pin_object, "PinLength").value_or(0.0);
      pin.visible = bool_field(pin_object, "PinVisible").value_or(true);
      pin.pin_shape = string_field(pin_object, "PinShape").value_or("Line");
      if (const auto* location = object_field(pin_object, "Location")) {
        pin.at.x = number_field(*location, "X").value_or(0.0);
        pin.at.y = number_field(*location, "Y").value_or(0.0);
      }
      pin.at.rotation = number_field(pin_object, "Rotation").value_or(0.0) * 180.0 / detail::kDisaPi;
      pin.name_attribute_id = string_field(pin_object, "PinName").value_or("");
      pin.number_attribute_id = string_field(pin_object, "PinNumber").value_or("");
      pin.name = detail::disa_attribute_value(attribute_values, string_field(pin_object, "PinName"), package,
                                              "$.Pin[" + std::to_string(index) + "].PinName");
      pin.number = detail::disa_attribute_value(attribute_values, string_field(pin_object, "PinNumber"), package,
                                                "$.Pin[" + std::to_string(index) + "].PinNumber");
      package.pins.push_back(std::move(pin));
    }
  }

  for (const auto& symbol_object : *symbols) {
    DisaSymbolRecord symbol;
    symbol.id = string_field(symbol_object, "ID").value_or("symbol");
    symbol.name = string_field(symbol_object, "Name").value_or(symbol.id);
    if (const auto* subparts = array_field(symbol_object, "SubPart")) {
      for (const auto& subpart_object : *subparts) {
        symbol.subparts.push_back({.name = string_field(subpart_object, "Name").value_or("1"),
                                   .shapes = string_array_field(subpart_object, "Shapes")});
      }
    }
    package.symbols.push_back(std::move(symbol));
  }
  validate_disa_symbol_package(package);
  return package;
}


}  // namespace disa_converter
