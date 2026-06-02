#include "kicad_interop/disa.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <exception>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

namespace kicad_interop {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;

// DISA JSON 按不可信外部输入处理：先做大小限制、JSON 结构校验和引用解析，再落到内部 DTO。
// 注释剥离只为兼容历史 fixture，不把 JSONC 扩展成对外承诺的输入格式。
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
  // DISA PinName/PinNumber 保存的是 SymbolAttribute 引用，而不是直接文本；引用缺失会把 pin 名称或
  // 编号变成空值，属于语义破坏，必须作为 blocking 诊断处理。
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

std::optional<LosslessSemanticSource> lossless_source_from_json(const Json& root, DisaSymbolPackage& package) {
  const auto found = root.find("KicadInteropLossless");
  if (found == root.end()) return std::nullopt;
  if (!found->is_object()) {
    package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_INVALID",
                                           "KicadInteropLossless must be a JSON object.",
                                           "$.KicadInteropLossless"));
    return std::nullopt;
  }

  auto schema_version = string_field(*found, "schemaVersion");
  auto format_id = string_field(*found, "formatId");
  auto content = string_field(*found, "content");
  if (!schema_version || !format_id || !content || *schema_version != "1.0" || format_id->empty() ||
      content->empty()) {
    package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_INVALID",
                                           "KicadInteropLossless requires schemaVersion=1.0, formatId and content.",
                                           "$.KicadInteropLossless"));
    return std::nullopt;
  }
  return LosslessSemanticSource{.schema_version = *schema_version, .format_id = *format_id, .content = *content};
}

void append_lossless_json(Json& root, const std::optional<LosslessSemanticSource>& lossless_source) {
  if (!lossless_source || lossless_source->schema_version.empty() || lossless_source->format_id.empty() ||
      lossless_source->content.empty()) {
    return;
  }
  root["KicadInteropLossless"] = {
      {"schemaVersion", lossless_source->schema_version},
      {"formatId", lossless_source->format_id},
      {"content", lossless_source->content},
  };
}

void validate_lossless_extension(DisaSymbolPackage& package) {
  // DISA 原生字段只能覆盖 KiCad 子集；携带 lossless 扩展时，必须先确认扩展内容与显式 DISA 摘要
  // 一致，再允许后续恢复完整 KiCad/GSch 源。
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

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_json(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-json-dsym"};
  if (source.size() > kMaxDisaBytes) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM exceeds max input size."));
    return package;
  }

  Json root;
  try {
    root = Json::parse(strip_json_comments(source));
  } catch (const std::exception& error) {
    package.diagnostics.push_back(blocking("INVALID_JSON", std::string("DISA JSON DSYM parse failed: ") + error.what()));
    return package;
  }
  if (!root.is_object()) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM root must be an object."));
    return package;
  }

  package.lossless_source = lossless_source_from_json(root, package);
  const auto* symbols = array_field(root, "Symbol");
  if (!symbols || symbols->empty()) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM is missing Symbol array.", "$.Symbol"));
    return package;
  }

  std::unordered_map<std::string, std::string> attribute_values;
  if (const auto* attributes = array_field(root, "SymbolAttribute")) {
    for (const auto& attribute : *attributes) {
      const auto id = string_field(attribute, "ID");
      const auto value = string_field(attribute, "Value");
      if (id && value) attribute_values[*id] = *value;
    }
  }

  std::vector<DisaPinRecord> pins;
  if (const auto* pin_array = array_field(root, "Pin")) {
    for (std::size_t index = 0; index < pin_array->size(); ++index) {
      const auto& pin_object = (*pin_array)[index];
      DisaPinRecord pin;
      pin.id = string_field(pin_object, "ID").value_or("pin");
      pin.electrical_type = string_field(pin_object, "ElectricalType").value_or("Power");
      pin.length = number_field(pin_object, "PinLength").value_or(0.0);
      pin.visible = bool_field(pin_object, "PinVisible").value_or(true);
      if (const auto* location = object_field(pin_object, "Location")) {
        pin.at.x = number_field(*location, "X").value_or(0.0);
        pin.at.y = number_field(*location, "Y").value_or(0.0);
      }
      pin.at.rotation = number_field(pin_object, "Rotation").value_or(0.0) * 180.0 / kPi;
      pin.name = attribute_value(attribute_values, string_field(pin_object, "PinName"), package,
                                 "$.Pin[" + std::to_string(index) + "].PinName");
      pin.number = attribute_value(attribute_values, string_field(pin_object, "PinNumber"), package,
                                   "$.Pin[" + std::to_string(index) + "].PinNumber");
      pins.push_back(std::move(pin));
    }
  }

  // 当前 DISA fixture 将 Pin 作为 SymbolPackage 级对象池处理，因此每个 Symbol 共享同一组 pin。
  // 如果未来 schema 引入 per-symbol pin 关联，应在 DTO 解析层补齐对象关系，不能让 IR 层靠猜测分配。
  for (const auto& symbol_object : *symbols) {
    DisaSymbolRecord symbol;
    symbol.id = string_field(symbol_object, "ID").value_or("symbol");
    symbol.name = string_field(symbol_object, "Name").value_or(symbol.id);
    symbol.pins = pins;
    package.symbols.push_back(std::move(symbol));
  }
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_symbol_package_json(const SymbolIR& symbol, int space, bool trailing_newline,
                                               const std::optional<LosslessSemanticSource>& lossless_source) {
  // serializer 只生成当前 PC 支持的最小 DISA 对象池，并通过扩展字段携带 KiCad 原文来支撑回转。
  // 几何、图元和高级属性未进入 DISA 原生字段前，不能伪造成外部 schema 字段。
  std::vector<const PinIR*> pins;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) pins.push_back(&pin);
  }

  Json root = Json::object();
  Json symbol_object = {
      {"ID", "s1"},
      {"IsHomogeneous", false},
      {"Name", symbol.name},
      {"Purpose", "Component"},
      {"SubPart", Json::array()},
      {"Tolerance", Json::array({{{"IsZero", true}, {"LimitsValue", 1e-8}, {"ToleranceType", "DistanceTolerance"}}})},
  };
  Json subpart = {{"Name", "1"}, {"Shapes", Json::array()}};
  for (std::size_t index = 0; index < pins.size(); ++index) {
    subpart["Shapes"].push_back("p" + std::to_string(index + 1U));
  }
  symbol_object["SubPart"].push_back(std::move(subpart));
  root["Symbol"] = Json::array({std::move(symbol_object)});

  root["SymbolAttribute"] = Json::array();
  root["Pin"] = Json::array();
  for (std::size_t index = 0; index < pins.size(); ++index) {
    const auto& pin = *pins[index];
    const std::string name_id = "a" + std::to_string(index * 2U + 1U);
    const std::string number_id = "a" + std::to_string(index * 2U + 2U);
    root["SymbolAttribute"].push_back(
        {{"ID", name_id}, {"Key", "Pin Name"}, {"Value", pin.name.value_or("")}, {"ValueVisible", true}});
    root["SymbolAttribute"].push_back(
        {{"ID", number_id}, {"Key", "Pin Number"}, {"Value", pin.number.value_or("")}, {"ValueVisible", true}});
    root["Pin"].push_back({
        {"ID", "p" + std::to_string(index + 1U)},
        {"Attribute", Json::array()},
        {"Depth", index + 1U},
        {"ElectricalType", disa_electrical_type(pin.electrical_type)},
        {"Location", {{"X", pin.at ? pin.at->x : 0.0}, {"Y", pin.at ? pin.at->y : 0.0}}},
        {"PinColor", "880000FF"},
        {"PinLength", pin.length.value_or(0.0)},
        {"PinName", name_id},
        {"PinNumber", number_id},
        {"PinVisible", pin.hidden != true},
        {"Rotation", pin.at ? pin.at->rotation * kPi / 180.0 : 0.0},
    });
  }
  append_lossless_json(root, lossless_source);

  std::string text = root.dump(space > 0 ? space : -1);
  if (trailing_newline) text.push_back('\n');
  return text;
}

}  // namespace kicad_interop
