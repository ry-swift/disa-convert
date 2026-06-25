#include "kicad_interop/disa.hpp"

#include <pugixml.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <iterator>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>

namespace kicad_interop {
namespace {

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;

// XML 路线与 JSON 路线保持独立解析，因为命名空间、危险构造、文本节点和转义规则都不同。二者只在
// DisaSymbolPackage DTO 之后汇合，避免把格式安全细节泄漏到 IR 转换层。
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

KicadPoint point_child(pugi::xml_node node, const char* tag) {
  const auto point = node.child(tag);
  return point ? KicadPoint{.x = number_child(point, "X").value_or(0.0),
                            .y = number_child(point, "Y").value_or(0.0)}
               : KicadPoint{};
}

std::vector<std::string> text_children(pugi::xml_node node, const char* tag) {
  std::vector<std::string> values;
  for (auto child : node.children(tag)) values.emplace_back(child.child_value());
  return values;
}

std::optional<DisaToleranceRecord> tolerance_child(pugi::xml_node node) {
  const auto tolerance = node.child("Tolerance");
  if (!tolerance) return std::nullopt;
  DisaToleranceRecord record{.is_zero = bool_child(tolerance, "IsZero"),
                             .limits_value = number_child(tolerance, "LimitsValue"),
                             .tolerance_type = text_child(tolerance, "ToleranceType")};
  return record.is_zero || record.limits_value || record.tolerance_type
             ? std::optional<DisaToleranceRecord>(std::move(record))
             : std::nullopt;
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

std::string attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                            const std::optional<std::string>& reference,
                            DisaSymbolPackage& package, std::string path) {
  // SymbolAttribute 引用解析失败会让 pin 名称或编号变空，这会改变符号电气语义；不能降级成 warning
  // 继续导出。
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
  return found->second.value;
}

std::optional<LosslessSemanticSource> lossless_source_from_xml(pugi::xml_node root, DisaSymbolPackage& package) {
  const auto node = root.child("KicadInteropLossless");
  if (!node) return std::nullopt;

  auto schema_version = text_child(node, "SchemaVersion");
  if (!schema_version) schema_version = text_child(node, "schemaVersion");
  auto format_id = text_child(node, "FormatId");
  if (!format_id) format_id = text_child(node, "formatId");
  auto content = text_child(node, "Content");
  if (!content) content = text_child(node, "content");

  if (!schema_version || !format_id || !content || *schema_version != "1.0" || format_id->empty() ||
      content->empty()) {
    package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_INVALID",
                                           "KicadInteropLossless requires SchemaVersion=1.0, FormatId and Content.",
                                           "$.KicadInteropLossless"));
    return std::nullopt;
  }
  return LosslessSemanticSource{.schema_version = *schema_version, .format_id = *format_id, .content = *content};
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, std::string_view value) {
  auto child = parent.append_child(tag);
  child.text().set(std::string(value).c_str());
  return child;
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, const std::string& value) {
  return append_text(parent, tag, std::string_view(value));
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, const char* value) {
  return append_text(parent, tag, std::string_view(value == nullptr ? "" : value));
}

std::string format_disa_xml_decimal(double value) {
  const double normalized = std::abs(value) < 1e-12 ? 0.0 : value;
  std::ostringstream out;
  out << std::setprecision(15) << normalized;
  const auto text = out.str();
  return text == "-0" ? "0" : text;
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, double value) {
  return append_text(parent, tag, format_disa_xml_decimal(value));
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, bool value) {
  return append_text(parent, tag, value ? "true" : "false");
}

void append_point(pugi::xml_node parent, const char* tag, const KicadPoint& point) {
  auto node = parent.append_child(tag);
  append_text(node, "X", point.x);
  append_text(node, "Y", point.y);
}

void append_lossless_xml(pugi::xml_node root, const std::optional<LosslessSemanticSource>& lossless_source) {
  // lossless 扩展使用普通文本子节点保存原文，让 pugixml 负责转义括号、引号和换行；不要手写拼接
  // XML 片段，否则 KiCad S-expression 内容可能破坏 XML 结构。
  if (!lossless_source || lossless_source->schema_version.empty() || lossless_source->format_id.empty() ||
      lossless_source->content.empty()) {
    return;
  }
  auto node = root.append_child("KicadInteropLossless");
  append_text(node, "SchemaVersion", lossless_source->schema_version);
  append_text(node, "FormatId", lossless_source->format_id);
  append_text(node, "Content", lossless_source->content);
}

void validate_lossless_extension(DisaSymbolPackage& package) {
  if (!package.lossless_source) return;
  const auto restored = ir_from_lossless_source(*package.lossless_source);
  if (!restored) return;

  DisaSymbolPackage summary = package;
  summary.lossless_source.reset();
  SymbolLibraryIR projected_restored;
  projected_restored.generator = "disa-symbol-package";
  bool projection_ok = true;
  for (const auto& symbol : restored->symbols) {
    const auto content = serialize_disa_symbol_package_xml(symbol, false, std::nullopt);
    const auto projected = parse_disa_symbol_package_xml(content);
    if (has_blocking_disa_diagnostic(projected)) {
      projection_ok = false;
      break;
    }
    auto symbol_library = to_symbol_library_ir(projected);
    projected_restored.symbols.insert(projected_restored.symbols.end(),
                                      std::make_move_iterator(symbol_library.symbols.begin()),
                                      std::make_move_iterator(symbol_library.symbols.end()));
  }
  const auto& expected_summary = projection_ok ? projected_restored : *restored;
  const auto changes = validate_lossless_summary(to_symbol_library_ir(summary), expected_summary);
  if (changes.empty()) return;

  const auto& first = changes.front();
  package.diagnostics.push_back(blocking(
      "LOSSLESS_EXTENSION_MISMATCH",
      "Lossless extension summary mismatch: changeCount=" + std::to_string(changes.size()) +
          " firstDifferencePath=" + first.path + " before=" + first.before + " after=" + first.after,
      "$.KicadInteropLossless"));
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-xml-dsym"};
  if (source.size() > kMaxDisaBytes || has_unsafe_xml_construct(source)) {
    package.diagnostics.push_back(blocking("XML_UNSAFE_CONSTRUCT", "DISA XML DSYM contains unsafe or oversized XML."));
    return package;
  }

  const std::string source_text(source);
  pugi::xml_document document;
  const auto parsed = document.load_string(source_text.c_str(), pugi::parse_default);
  if (!parsed) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", std::string("DISA XML DSYM parse failed: ") + parsed.description()));
    return package;
  }

  const auto root = document.child("root");
  if (!root || std::string(root.attribute("xmlns").value()) != std::string(kDisaSymbolPackageXmlNamespace)) {
    package.diagnostics.push_back(blocking("XML_NAMESPACE_MISMATCH", "DISA XML DSYM namespace does not match SymbolPackage."));
    return package;
  }
  package.lossless_source = lossless_source_from_xml(root, package);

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
    package.symbol_texts.push_back({.id = text_child(node, "ID").value_or(""),
                                    .text = text_child(node, "Text").value_or("")});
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
    package.polycurves.push_back({.id = text_child(node, "ID").value_or(""),
                                  .curves = text_children(node, "Curve")});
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
    pin.at.rotation = number_child(pin_node, "Rotation").value_or(0.0) * 180.0 / kPi;
    pin.name_attribute_id = text_child(pin_node, "PinName").value_or("");
    pin.number_attribute_id = text_child(pin_node, "PinNumber").value_or("");
    pin.name = attribute_value(attribute_values, text_child(pin_node, "PinName"), package,
                               "$.Pin[" + std::to_string(pin_index) + "].PinName");
    pin.number = attribute_value(attribute_values, text_child(pin_node, "PinNumber"), package,
                                 "$.Pin[" + std::to_string(pin_index) + "].PinNumber");
    package.pins.push_back(std::move(pin));
    ++pin_index;
  }

  for (auto symbol_node : root.children("Symbol")) {
    DisaSymbolRecord symbol;
    symbol.id = text_child(symbol_node, "ID").value_or("symbol");
    symbol.name = text_child(symbol_node, "Name").value_or(symbol.id);
    symbol.is_homogeneous = bool_child(symbol_node, "IsHomogeneous");
    symbol.purpose = text_child(symbol_node, "Purpose");
    symbol.tolerance = tolerance_child(symbol_node);
    for (auto subpart_node : symbol_node.children("SubPart")) {
      symbol.subparts.push_back({.name = text_child(subpart_node, "Name").value_or("1"),
                                 .shapes = text_children(subpart_node, "Shapes")});
    }
    package.symbols.push_back(std::move(symbol));
  }
  if (package.symbols.empty()) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", "DISA XML DSYM is missing Symbol records.", "$.Symbol"));
  }
  validate_disa_symbol_package(package);
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_symbol_package_xml(const SymbolIR& symbol, bool trailing_newline,
                                              const std::optional<LosslessSemanticSource>& lossless_source) {
  std::size_t next_id = 0;
  auto id = [&]() { return "g" + std::to_string(++next_id); };
  auto at_point = [](const std::optional<KicadAt>& at) {
    return KicadPoint{.x = at ? at->x : 0.0, .y = at ? at->y : 0.0};
  };
  auto font_size = [](const std::optional<TextEffects>& effects) -> std::optional<double> {
    if (!effects || !effects->font || !effects->font->size) return std::nullopt;
    return effects->font->size->x;
  };
  auto text_rotation = [](const std::optional<KicadAt>& at) { return at ? at->rotation * kPi / 180.0 : 0.0; };
  auto line_visible = [](const std::optional<StrokeStyle>& stroke) {
    if (stroke && stroke->visible) return *stroke->visible;
    if (stroke && stroke->width) return std::abs(*stroke->width) > 1e-12;
    return true;
  };
  auto line_width = [&](const std::optional<StrokeStyle>& stroke) {
    if (!line_visible(stroke)) return 0.0;
    return stroke && stroke->width ? *stroke->width : 0.254;
  };

  pugi::xml_document document;
  auto declaration = document.prepend_child(pugi::node_declaration);
  declaration.append_attribute("version") = "1.0";
  auto root = document.append_child("root");
  root.append_attribute("xmlns") = kDisaSymbolPackageXmlNamespace.data();

  auto append_text2d = [&](std::string_view text, const std::optional<TextEffects>& effects,
                           const std::optional<KicadAt>& at, bool force = false) -> std::string {
    if (!force && !effects && !at) return {};
    const std::string font_id = id();
    const auto* font = effects && effects->font ? &*effects->font : nullptr;
    auto font_node = root.append_child("FontDefinition");
    append_text(font_node, "ID", font_id);
    append_text(font_node, "Align", "CenterLeft");
    append_text(font_node, "CharSpace", 0.0);
    append_text(font_node, "FontFamily", font && font->face ? *font->face : "Arial");
    append_text(font_node, "Italic", font && font->italic ? *font->italic : false);
    append_text(font_node, "LineSpace", 0.0);
    append_text(font_node, "Overline", false);
    append_text(font_node, "Strikenout", false);
    append_text(font_node, "Underline", false);
    append_text(font_node, "Width", 0.0);
    append_text(font_node, "Weight", font && font->bold == true ? 700.0 : 0.0);

    const std::string text_id = id();
    auto text_node = root.append_child("Text2D");
    append_text(text_node, "ID", text_id);
    append_text(text_node, "FontDefinition", font_id);
    append_text(text_node, "FontSize", font_size(effects).value_or(0.635));
    append_text(text_node, "Mirror", false);
    append_point(text_node, "OriginPoint", at_point(at));
    append_text(text_node, "Rotation", text_rotation(at));
    append_text(text_node, "Text", std::string(text));
    return text_id;
  };

  auto append_attribute = [&](std::string_view key, std::string_view value,
                              const std::optional<TextEffects>& effects,
                              const std::optional<KicadAt>& at, bool visible) {
    const std::string attribute_id = id();
    auto attribute = root.append_child("SymbolAttribute");
    append_text(attribute, "ID", attribute_id);
    append_text(attribute, "Key", std::string(key));
    const auto text_id = append_text2d(value, effects, at);
    if (!text_id.empty()) append_text(attribute, "Text", text_id);
    append_text(attribute, "Value", std::string(value));
    append_text(attribute, "ValueVisible", visible);
    return attribute_id;
  };

  auto append_symbol_shape = [&](const GraphicItemIR& graphic) -> std::string {
    const auto& ast = graphic.ast;
    const std::string geometry_id = id();
    if (ast.kind == "rectangle") {
      const auto start = ast.start.value_or(KicadPoint{});
      const auto end = ast.end.value_or(start);
      auto rect = root.append_child("Rectangle");
      append_text(rect, "ID", geometry_id);
      append_point(rect, "Position", KicadPoint{.x = std::min(start.x, end.x), .y = std::max(start.y, end.y)});
      append_text(rect, "Width", std::abs(end.x - start.x));
      append_text(rect, "Height", std::abs(end.y - start.y));
      append_text(rect, "Rotation", 0.0);
    } else if (ast.kind == "circle") {
      auto circle = root.append_child("Circle2D");
      append_text(circle, "ID", geometry_id);
      append_point(circle, "CenterPoint", ast.center.value_or(KicadPoint{}));
      append_text(circle, "Radius", ast.radius.value_or(0.0));
    } else if (ast.kind == "arc") {
      const auto start = ast.start.value_or(KicadPoint{});
      const auto mid = ast.mid.value_or(start);
      const auto end = ast.end.value_or(start);
      const double d = 2.0 * (start.x * (mid.y - end.y) + mid.x * (end.y - start.y) +
                              end.x * (start.y - mid.y));
      KicadPoint center{};
      if (std::abs(d) > 1e-9) {
        center.x = ((start.x * start.x + start.y * start.y) * (mid.y - end.y) +
                    (mid.x * mid.x + mid.y * mid.y) * (end.y - start.y) +
                    (end.x * end.x + end.y * end.y) * (start.y - mid.y)) /
                   d;
        center.y = ((start.x * start.x + start.y * start.y) * (end.x - mid.x) +
                    (mid.x * mid.x + mid.y * mid.y) * (start.x - end.x) +
                    (end.x * end.x + end.y * end.y) * (mid.x - start.x)) /
                   d;
      }
      auto arc = root.append_child("Arc2D");
      append_text(arc, "ID", geometry_id);
      append_point(arc, "CenterPoint", center);
      append_text(arc, "Radius", std::hypot(start.x - center.x, start.y - center.y));
      append_text(arc, "StartAngle", std::atan2(start.y - center.y, start.x - center.x));
      append_text(arc, "EndAngle", std::atan2(end.y - center.y, end.x - center.x));
    } else if (ast.kind == "text") {
      const auto text_id = append_text2d(ast.value.value_or(""), ast.effects, ast.at, true);
      auto text = root.append_child("SymbolText");
      append_text(text, "ID", geometry_id);
      append_text(text, "Depth", 0.0);
      append_text(text, "FillColor", "000000FF");
      append_text(text, "Text", text_id);
      return geometry_id;
    } else {
      auto poly = root.append_child("Polycurve2D");
      append_text(poly, "ID", geometry_id);
      for (std::size_t index = 1; index < ast.points.size(); ++index) {
        const std::string line_id = id();
        auto line = root.append_child("LineSegment2D");
        append_text(line, "ID", line_id);
        append_point(line, "StartPoint", ast.points[index - 1U]);
        append_point(line, "EndPoint", ast.points[index]);
        append_text(poly, "Curve", line_id);
      }
    }
    const std::string shape_id = id();
    auto shape = root.append_child("SymbolShape");
    append_text(shape, "ID", shape_id);
    append_text(shape, "FillColor", "00000000");
    append_text(shape, "FillLineWidth", 1.0);
    append_text(shape, "FillStyle", disa_fill_style(ast.fill));
    append_text(shape, "FillVisible", disa_fill_visible(ast.fill));
    append_text(shape, "LineColor", "A00000FF");
    append_text(shape, "LineStyle", ast.stroke && ast.stroke->type ? *ast.stroke->type : "Solid");
    append_text(shape, "LineVisible", line_visible(ast.stroke));
    append_text(shape, "LineWidth", line_width(ast.stroke));
    append_text(shape, "Mirror", false);
    append_text(shape, "Shape", geometry_id);
    return shape_id;
  };

  auto symbol_node = root.append_child("Symbol");
  append_text(symbol_node, "ID", "s1");
  append_text(symbol_node, "Name", symbol.name);
  if (symbol.disa_metadata) {
    if (symbol.disa_metadata->is_homogeneous) {
      append_text(symbol_node, "IsHomogeneous", *symbol.disa_metadata->is_homogeneous);
    }
    if (symbol.disa_metadata->purpose) append_text(symbol_node, "Purpose", *symbol.disa_metadata->purpose);
  }
  for (const auto& unit : symbol.units) {
    auto subpart = symbol_node.append_child("SubPart");
    append_text(subpart, "Name", unit.name);
    for (const auto& graphic : unit.graphics) append_text(subpart, "Shapes", append_symbol_shape(graphic));
    for (const auto& pin : unit.pins) {
      const auto name_id = append_attribute("Pin Name", pin.name.value_or(""), pin.name_effects, pin.name_at, true);
      const auto number_id =
          append_attribute("Pin Number", pin.number.value_or(""), pin.number_effects, pin.number_at, true);
      const std::string pin_id = id();
      auto pin_node = root.append_child("Pin");
      append_text(pin_node, "ID", pin_id);
      append_text(pin_node, "ElectricalType", disa_electrical_type(pin.electrical_type));
      auto location = pin_node.append_child("Location");
      append_text(location, "X", pin.at ? pin.at->x : 0.0);
      append_text(location, "Y", pin.at ? pin.at->y : 0.0);
      append_text(pin_node, "PinColor", "880000FF");
      append_text(pin_node, "PinLength", pin.length.value_or(0.0));
      append_text(pin_node, "PinName", name_id);
      append_text(pin_node, "PinNumber", number_id);
      append_text(pin_node, "PinShape", disa_pin_shape(pin.graphic_style));
      append_text(pin_node, "PinVisible", pin.hidden != true);
      append_text(pin_node, "Rotation", pin.at ? pin.at->rotation * kPi / 180.0 : 0.0);
      append_text(subpart, "Shapes", pin_id);
    }
  }
  if (symbol.disa_metadata && (symbol.disa_metadata->tolerance_is_zero ||
                               symbol.disa_metadata->tolerance_limits_value ||
                               symbol.disa_metadata->tolerance_type)) {
    auto tolerance = symbol_node.append_child("Tolerance");
    if (symbol.disa_metadata->tolerance_is_zero) {
      append_text(tolerance, "IsZero", *symbol.disa_metadata->tolerance_is_zero);
    }
    if (symbol.disa_metadata->tolerance_limits_value) {
      append_text(tolerance, "LimitsValue", *symbol.disa_metadata->tolerance_limits_value);
    }
    if (symbol.disa_metadata->tolerance_type) {
      append_text(tolerance, "ToleranceType", *symbol.disa_metadata->tolerance_type);
    }
  }
  for (const auto& property : symbol.properties) {
    if (property.synthesized) continue;
    append_attribute(property.key, property.value, property.effects, property.at, property.hidden != true);
  }
  append_lossless_xml(root, lossless_source);

  std::ostringstream out;
  document.save(out, "  ");
  return apply_trailing_newline_policy(out.str(), trailing_newline);
}

}  // namespace kicad_interop
