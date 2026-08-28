#include "disa_converter/disa.hpp"

#include "disa_symbol_common.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

namespace disa_converter {
namespace {

// XML 路线与 JSON 路线保持独立解析，因为命名空间、危险构造、文本节点和转义规则都不同。二者只在
// DisaSymbolPackage DTO 之后汇合，避免把格式安全细节泄漏到 IR 转换层。

bool is_space(char ch) {
  return ch == ' ' || ch == '\n' || ch == '\r' || ch == '\t';
}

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

bool has_unsafe_xml_construct(std::string_view source) {
  // pugixml 默认不会展开 DTD，但这里仍提前拒绝 PI、DOCTYPE 和实体声明等构造；这样未来解析选项
  // 调整时，也不容易意外打开 XML 外部实体或类似风险。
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

std::optional<std::string> text_child(pugi::xml_node node, const char* tag) {
  const auto child = node.child(tag);
  return child ? std::optional<std::string>(child.child_value()) : std::nullopt;
}

std::optional<double> number_child(pugi::xml_node node, const char* tag) {
  const auto value = text_child(node, tag);
  if (!value) return std::nullopt;
  try {
    std::size_t parsed = 0;
    const double result = std::stod(*value, &parsed);
    return parsed == value->size() ? std::optional<double>(result) : std::nullopt;
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

std::optional<bool> bool_child(pugi::xml_node node, const char* tag) {
  const auto value = text_child(node, tag);
  if (value && *value == "true") return true;
  if (value && *value == "false") return false;
  return std::nullopt;
}

Point2D point_child(pugi::xml_node node, const char* tag) {
  const auto point = node.child(tag);
  return point ? Point2D{.x = number_child(point, "X").value_or(0.0), .y = number_child(point, "Y").value_or(0.0)}
               : Point2D{};
}

std::vector<std::string> text_children(pugi::xml_node node, const char* tag) {
  std::vector<std::string> values;
  for (auto child : node.children(tag)) values.emplace_back(child.child_value());
  return values;
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-xml-dsym"};
  if (source.size() > detail::kMaxDisaSymbolPackageBytes || has_unsafe_xml_construct(source)) {
    package.diagnostics.push_back(
        detail::disa_blocking("XML_UNSAFE_CONSTRUCT", "DISA XML DSYM contains unsafe or oversized XML."));
    return package;
  }

  const std::string source_text(source);
  pugi::xml_document document;
  const auto parsed = document.load_string(source_text.c_str(), pugi::parse_default);
  if (!parsed) {
    package.diagnostics.push_back(
        detail::disa_blocking("XML_MALFORMED", std::string("DISA XML DSYM parse failed: ") + parsed.description()));
    return package;
  }

  const auto root = document.child("root");
  if (!root || std::string(root.attribute("xmlns").value()) != std::string(kDisaSymbolPackageXmlNamespace)) {
    package.diagnostics.push_back(
        detail::disa_blocking("XML_NAMESPACE_MISMATCH", "DISA XML DSYM namespace does not match SymbolPackage."));
    return package;
  }

  for (auto attribute : root.children("SymbolAttribute")) {
    package.attributes.push_back({.id = text_child(attribute, "ID").value_or(""),
                                  .key = text_child(attribute, "Key").value_or(""),
                                  .value = text_child(attribute, "Value").value_or(""),
                                  .text = text_child(attribute, "Text").value_or(""),
                                  .value_visible = bool_child(attribute, "ValueVisible").value_or(true)});
  }
  std::unordered_map<std::string, DisaSymbolAttributeRecord> attribute_values;
  for (const auto& attribute : package.attributes) {
    if (!attribute.id.empty()) attribute_values.emplace(attribute.id, attribute);
  }

  for (auto node : root.children("FontDefinition")) {
    package.font_definitions.push_back({.id = text_child(node, "ID").value_or(""),
                                        .align = text_child(node, "Align").value_or(""),
                                        .font_family = text_child(node, "FontFamily").value_or(""),
                                        .italic = bool_child(node, "Italic"),
                                        .weight = number_child(node, "Weight")});
  }
  for (auto node : root.children("Text2D")) {
    package.texts.push_back({.id = text_child(node, "ID").value_or(""),
                             .font_definition = text_child(node, "FontDefinition").value_or(""),
                             .font_size = number_child(node, "FontSize"),
                             .origin = point_child(node, "OriginPoint"),
                             .rotation = number_child(node, "Rotation").value_or(0.0),
                             .text = text_child(node, "Text").value_or("")});
  }
  for (auto node : root.children("SymbolText")) {
    package.symbol_texts.push_back(
        {.id = text_child(node, "ID").value_or(""), .text = text_child(node, "Text").value_or("")});
  }
  for (auto node : root.children("Rectangle")) {
    package.rectangles.push_back({.id = text_child(node, "ID").value_or(""),
                                  .position = point_child(node, "Position"),
                                  .width = number_child(node, "Width").value_or(0.0),
                                  .height = number_child(node, "Height").value_or(0.0),
                                  .rotation = number_child(node, "Rotation").value_or(0.0)});
  }
  for (auto node : root.children("LineSegment2D")) {
    package.line_segments.push_back({.id = text_child(node, "ID").value_or(""),
                                     .start = point_child(node, "StartPoint"),
                                     .end = point_child(node, "EndPoint")});
  }
  for (auto node : root.children("Polycurve2D")) {
    package.polycurves.push_back({.id = text_child(node, "ID").value_or(""), .curves = text_children(node, "Curve")});
  }
  for (auto node : root.children("Circle2D")) {
    package.circles.push_back({.id = text_child(node, "ID").value_or(""),
                               .center = point_child(node, "CenterPoint"),
                               .radius = number_child(node, "Radius").value_or(0.0)});
  }
  for (auto node : root.children("Arc2D")) {
    package.arcs.push_back({.id = text_child(node, "ID").value_or(""),
                            .center = point_child(node, "CenterPoint"),
                            .radius = number_child(node, "Radius").value_or(0.0),
                            .start_angle = number_child(node, "StartAngle").value_or(0.0),
                            .end_angle = number_child(node, "EndAngle").value_or(0.0)});
  }
  for (auto node : root.children("SymbolShape")) {
    package.symbol_shapes.push_back({.id = text_child(node, "ID").value_or(""),
                                     .shape = text_child(node, "Shape").value_or(""),
                                     .line_width = number_child(node, "LineWidth"),
                                     .line_style = text_child(node, "LineStyle"),
                                     .fill_style = text_child(node, "FillStyle"),
                                     .line_visible = bool_child(node, "LineVisible")});
  }

  std::size_t pin_index = 0;
  for (auto pin_node : root.children("Pin")) {
    DisaPinRecord pin;
    pin.id = text_child(pin_node, "ID").value_or("pin");
    pin.electrical_type = text_child(pin_node, "ElectricalType").value_or("Power");
    pin.length = number_child(pin_node, "PinLength").value_or(0.0);
    pin.visible = bool_child(pin_node, "PinVisible").value_or(true);
    pin.pin_shape = text_child(pin_node, "PinShape").value_or("Line");
    const auto location = pin_node.child("Location");
    pin.at.x = number_child(location, "X").value_or(0.0);
    pin.at.y = number_child(location, "Y").value_or(0.0);
    pin.at.rotation = number_child(pin_node, "Rotation").value_or(0.0) * 180.0 / detail::kDisaPi;
    pin.name_attribute_id = text_child(pin_node, "PinName").value_or("");
    pin.number_attribute_id = text_child(pin_node, "PinNumber").value_or("");
    pin.name = detail::disa_attribute_value(attribute_values, text_child(pin_node, "PinName"), package,
                                            "$.Pin[" + std::to_string(pin_index) + "].PinName");
    pin.number = detail::disa_attribute_value(attribute_values, text_child(pin_node, "PinNumber"), package,
                                              "$.Pin[" + std::to_string(pin_index) + "].PinNumber");
    package.pins.push_back(std::move(pin));
    ++pin_index;
  }

  for (auto symbol_node : root.children("Symbol")) {
    DisaSymbolRecord symbol;
    symbol.id = text_child(symbol_node, "ID").value_or("symbol");
    symbol.name = text_child(symbol_node, "Name").value_or(symbol.id);
    for (auto subpart_node : symbol_node.children("SubPart")) {
      symbol.subparts.push_back(
          {.name = text_child(subpart_node, "Name").value_or("1"), .shapes = text_children(subpart_node, "Shapes")});
    }
    package.symbols.push_back(std::move(symbol));
  }
  if (package.symbols.empty()) {
    package.diagnostics.push_back(
        detail::disa_blocking("XML_MALFORMED", "DISA XML DSYM is missing Symbol records.", "$.Symbol"));
  }
  validate_disa_symbol_package(package);
  return package;
}


}  // namespace disa_converter
