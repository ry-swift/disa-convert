#include "kicad_interop/disa.hpp"

#include <pugixml.hpp>

#include <cmath>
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
  return found->second;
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

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, double value) {
  return append_text(parent, tag, format_s_expr_decimal(value));
}

pugi::xml_node append_text(pugi::xml_node parent, const char* tag, bool value) {
  return append_text(parent, tag, value ? "true" : "false");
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
  const auto changes = validate_lossless_summary(to_symbol_library_ir(summary), *restored);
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

  std::unordered_map<std::string, std::string> attribute_values;
  for (auto attribute : root.children("SymbolAttribute")) {
    const auto id = text_child(attribute, "ID");
    const auto value = text_child(attribute, "Value");
    if (id && value) attribute_values[*id] = *value;
  }

  std::vector<DisaPinRecord> pins;
  std::size_t pin_index = 0;
  for (auto pin_node : root.children("Pin")) {
    DisaPinRecord pin;
    pin.id = text_child(pin_node, "ID").value_or("pin");
    pin.electrical_type = text_child(pin_node, "ElectricalType").value_or("Power");
    pin.length = number_child(pin_node, "PinLength").value_or(0.0);
    pin.visible = bool_child(pin_node, "PinVisible").value_or(true);
    const auto location = pin_node.child("Location");
    pin.at.x = number_child(location, "X").value_or(0.0);
    pin.at.y = number_child(location, "Y").value_or(0.0);
    pin.at.rotation = number_child(pin_node, "Rotation").value_or(0.0) * 180.0 / kPi;
    pin.name = attribute_value(attribute_values, text_child(pin_node, "PinName"), package,
                               "$.Pin[" + std::to_string(pin_index) + "].PinName");
    pin.number = attribute_value(attribute_values, text_child(pin_node, "PinNumber"), package,
                                 "$.Pin[" + std::to_string(pin_index) + "].PinNumber");
    pins.push_back(std::move(pin));
    ++pin_index;
  }

  // 与 JSON 路线保持同一对象模型：当前 XML DSYM 中 Pin 是包级对象池，Symbol 记录只提供符号身份
  // 和共享 pin 集合的宿主关系。
  for (auto symbol_node : root.children("Symbol")) {
    DisaSymbolRecord symbol;
    symbol.id = text_child(symbol_node, "ID").value_or("symbol");
    symbol.name = text_child(symbol_node, "Name").value_or(symbol.id);
    symbol.pins = pins;
    package.symbols.push_back(std::move(symbol));
  }
  if (package.symbols.empty()) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", "DISA XML DSYM is missing Symbol records.", "$.Symbol"));
  }
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_symbol_package_xml(const SymbolIR& symbol, bool trailing_newline,
                                              const std::optional<LosslessSemanticSource>& lossless_source) {
  // XML 输出固定 DISA 命名空间和对象池结构，确保 PC 侧或外部工具可以按 SymbolPackage schema 读取，
  // 而不是依赖本工具的临时节点顺序假设。
  std::vector<const PinIR*> pins;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) pins.push_back(&pin);
  }

  pugi::xml_document document;
  auto declaration = document.prepend_child(pugi::node_declaration);
  declaration.append_attribute("version") = "1.0";
  auto root = document.append_child("root");
  root.append_attribute("xmlns") = kDisaSymbolPackageXmlNamespace.data();

  auto symbol_node = root.append_child("Symbol");
  append_text(symbol_node, "ID", "s1");
  append_text(symbol_node, "IsHomogeneous", false);
  append_text(symbol_node, "Name", symbol.name);
  append_text(symbol_node, "Purpose", "Component");
  auto subpart = symbol_node.append_child("SubPart");
  append_text(subpart, "Name", "1");
  for (std::size_t index = 0; index < pins.size(); ++index) append_text(subpart, "Shapes", "p" + std::to_string(index + 1U));
  auto tolerance = symbol_node.append_child("Tolerance");
  append_text(tolerance, "IsZero", true);
  append_text(tolerance, "LimitsValue", "1e-8");
  append_text(tolerance, "ToleranceType", "DistanceTolerance");

  for (std::size_t index = 0; index < pins.size(); ++index) {
    const auto& pin = *pins[index];
    const std::string name_id = "a" + std::to_string(index * 2U + 1U);
    const std::string number_id = "a" + std::to_string(index * 2U + 2U);
    auto name_attribute = root.append_child("SymbolAttribute");
    append_text(name_attribute, "ID", name_id);
    append_text(name_attribute, "Key", "Pin Name");
    append_text(name_attribute, "Value", pin.name.value_or(""));
    append_text(name_attribute, "ValueVisible", true);
    auto number_attribute = root.append_child("SymbolAttribute");
    append_text(number_attribute, "ID", number_id);
    append_text(number_attribute, "Key", "Pin Number");
    append_text(number_attribute, "Value", pin.number.value_or(""));
    append_text(number_attribute, "ValueVisible", true);

    auto pin_node = root.append_child("Pin");
    append_text(pin_node, "ID", "p" + std::to_string(index + 1U));
    append_text(pin_node, "Depth", static_cast<double>(index + 1U));
    append_text(pin_node, "ElectricalType", disa_electrical_type(pin.electrical_type));
    auto location = pin_node.append_child("Location");
    append_text(location, "X", pin.at ? pin.at->x : 0.0);
    append_text(location, "Y", pin.at ? pin.at->y : 0.0);
    append_text(pin_node, "PinColor", "880000FF");
    append_text(pin_node, "PinLength", pin.length.value_or(0.0));
    append_text(pin_node, "PinName", name_id);
    append_text(pin_node, "PinNumber", number_id);
    append_text(pin_node, "PinVisible", pin.hidden != true);
    append_text(pin_node, "Rotation", pin.at ? pin.at->rotation * kPi / 180.0 : 0.0);
  }
  append_lossless_xml(root, lossless_source);

  std::ostringstream out;
  document.save(out, "  ");
  return apply_trailing_newline_policy(out.str(), trailing_newline);
}

}  // namespace kicad_interop
