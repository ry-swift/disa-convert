#include "kicad_interop/disa.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <exception>
#include <iterator>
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

KicadPoint point_field(const Json& object, std::string_view key) {
  const auto* point = object_field(object, key);
  return point ? KicadPoint{.x = number_field(*point, "X").value_or(0.0),
                            .y = number_field(*point, "Y").value_or(0.0)}
               : KicadPoint{};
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

std::optional<DisaToleranceRecord> tolerance_field(const Json& object) {
  const Json* tolerance = object_field(object, "Tolerance");
  if (tolerance == nullptr) {
    if (const auto* values = array_field(object, "Tolerance"); values && !values->empty() && values->front().is_object()) {
      tolerance = &values->front();
    }
  }
  if (tolerance == nullptr) return std::nullopt;

  DisaToleranceRecord record{.is_zero = bool_field(*tolerance, "IsZero"),
                             .limits_value = number_field(*tolerance, "LimitsValue"),
                             .tolerance_type = string_field(*tolerance, "ToleranceType")};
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
  return found->second.value;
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

std::optional<SymbolLibraryIR> project_restored_to_disa_summary(const SymbolLibraryIR& restored) {
  SymbolLibraryIR projected;
  projected.generator = "disa-symbol-package";
  for (const auto& symbol : restored.symbols) {
    const auto content = serialize_disa_symbol_package_json(symbol, 2, false, std::nullopt);
    const auto package = parse_disa_symbol_package_json(content);
    if (has_blocking_disa_diagnostic(package)) return std::nullopt;
    auto symbol_library = to_symbol_library_ir(package);
    projected.symbols.insert(projected.symbols.end(), std::make_move_iterator(symbol_library.symbols.begin()),
                             std::make_move_iterator(symbol_library.symbols.end()));
  }
  return projected;
}

void validate_lossless_extension(DisaSymbolPackage& package) {
  // DISA 原生字段只能覆盖 KiCad 子集；携带 lossless 扩展时，必须先确认扩展内容与显式 DISA 摘要
  // 一致，再允许后续恢复完整 KiCad/GSch 源。
  if (!package.lossless_source) return;
  const auto restored = ir_from_lossless_source(*package.lossless_source);
  if (!restored) return;

  DisaSymbolPackage summary = package;
  summary.lossless_source.reset();
  const auto projected_restored = project_restored_to_disa_summary(*restored).value_or(*restored);
  const auto changes = validate_lossless_summary(to_symbol_library_ir(summary), projected_restored);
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
    bool comments_ok = true;
    const auto stripped = strip_json_comments(source, comments_ok);
    if (!comments_ok) {
      package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DSYM contains unterminated block comment."));
      return package;
    }
    root = Json::parse(stripped);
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
      package.symbol_texts.push_back({.id = string_field(item, "ID").value_or(""),
                                      .text = string_field(item, "Text").value_or("")});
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
      package.polycurves.push_back({.id = string_field(item, "ID").value_or(""),
                                    .curves = string_array_field(item, "Curve")});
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
      pin.at.rotation = number_field(pin_object, "Rotation").value_or(0.0) * 180.0 / kPi;
      pin.name_attribute_id = string_field(pin_object, "PinName").value_or("");
      pin.number_attribute_id = string_field(pin_object, "PinNumber").value_or("");
      pin.name = attribute_value(attribute_values, string_field(pin_object, "PinName"), package,
                                 "$.Pin[" + std::to_string(index) + "].PinName");
      pin.number = attribute_value(attribute_values, string_field(pin_object, "PinNumber"), package,
                                   "$.Pin[" + std::to_string(index) + "].PinNumber");
      package.pins.push_back(std::move(pin));
    }
  }

  for (const auto& symbol_object : *symbols) {
    DisaSymbolRecord symbol;
    symbol.id = string_field(symbol_object, "ID").value_or("symbol");
    symbol.name = string_field(symbol_object, "Name").value_or(symbol.id);
    symbol.is_homogeneous = bool_field(symbol_object, "IsHomogeneous");
    symbol.purpose = string_field(symbol_object, "Purpose");
    symbol.tolerance = tolerance_field(symbol_object);
    if (const auto* subparts = array_field(symbol_object, "SubPart")) {
      for (const auto& subpart_object : *subparts) {
        symbol.subparts.push_back({.name = string_field(subpart_object, "Name").value_or("1"),
                                   .shapes = string_array_field(subpart_object, "Shapes")});
      }
    }
    package.symbols.push_back(std::move(symbol));
  }
  validate_disa_symbol_package(package);
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_symbol_package_json(const SymbolIR& symbol, int space, bool trailing_newline,
                                               const std::optional<LosslessSemanticSource>& lossless_source) {
  std::size_t next_id = 0;
  auto id = [&]() { return "g" + std::to_string(++next_id); };
  auto point_json = [](const KicadPoint& point) { return Json{{"X", point.x}, {"Y", point.y}}; };
  auto at_point_json = [](const std::optional<KicadAt>& at) {
    return Json{{"X", at ? at->x : 0.0}, {"Y", at ? at->y : 0.0}};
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

  Json root = Json::object();
  root["Rectangle"] = Json::array();
  root["LineSegment2D"] = Json::array();
  root["Polycurve2D"] = Json::array();
  root["Circle2D"] = Json::array();
  root["Arc2D"] = Json::array();
  root["FontDefinition"] = Json::array();
  root["Text2D"] = Json::array();
  root["SymbolText"] = Json::array();
  root["SymbolAttribute"] = Json::array();
  root["SymbolShape"] = Json::array();
  root["Pin"] = Json::array();

  auto append_text = [&](std::string_view text, const std::optional<TextEffects>& effects,
                         const std::optional<KicadAt>& at, bool force = false) -> std::string {
    if (!force && !effects && !at) return {};
    const std::string font_id = id();
    const auto* font = effects && effects->font ? &*effects->font : nullptr;
    root["FontDefinition"].push_back({{"ID", font_id},
                                      {"Align", "CenterLeft"},
                                      {"CharSpace", 0},
                                      {"FontFamily", font && font->face ? *font->face : "Arial"},
                                      {"Italic", font && font->italic ? *font->italic : false},
                                      {"LineSpace", 0},
                                      {"Overline", false},
                                      {"Strikenout", false},
                                      {"Underline", false},
                                      {"Width", 0},
                                      {"Weight", font && font->bold == true ? 700 : 0}});
    const std::string text_id = id();
    root["Text2D"].push_back({{"ID", text_id},
                              {"FontDefinition", font_id},
                              {"FontSize", font_size(effects).value_or(0.635)},
                              {"Mirror", false},
                              {"OriginPoint", at_point_json(at)},
                              {"Rotation", text_rotation(at)},
                              {"Text", std::string(text)}});
    return text_id;
  };

  auto append_attribute = [&](std::string_view key, std::string_view value,
                              const std::optional<TextEffects>& effects,
                              const std::optional<KicadAt>& at, bool visible) {
    const std::string attribute_id = id();
    Json attribute = {{"ID", attribute_id},
                      {"Key", std::string(key)},
                      {"KeyVisible", false},
                      {"Value", std::string(value)},
                      {"ValueVisible", visible}};
    const auto text_id = append_text(value, effects, at);
    if (!text_id.empty()) attribute["Text"] = text_id;
    root["SymbolAttribute"].push_back(std::move(attribute));
    return attribute_id;
  };

  auto append_symbol_shape = [&](const GraphicItemIR& graphic) -> std::string {
    const auto& ast = graphic.ast;
    const std::string geometry_id = id();
    if (ast.kind == "rectangle") {
      const auto start = ast.start.value_or(KicadPoint{});
      const auto end = ast.end.value_or(start);
      root["Rectangle"].push_back({{"ID", geometry_id},
                                   {"Position", point_json({.x = std::min(start.x, end.x),
                                                            .y = std::max(start.y, end.y)})},
                                   {"Width", std::abs(end.x - start.x)},
                                   {"Height", std::abs(end.y - start.y)},
                                   {"Rotation", 0}});
    } else if (ast.kind == "circle") {
      root["Circle2D"].push_back({{"ID", geometry_id},
                                  {"CenterPoint", point_json(ast.center.value_or(KicadPoint{}))},
                                  {"Radius", ast.radius.value_or(0.0)}});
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
      const double radius = std::hypot(start.x - center.x, start.y - center.y);
      root["Arc2D"].push_back({{"ID", geometry_id},
                               {"CenterPoint", point_json(center)},
                               {"Radius", radius},
                               {"StartAngle", std::atan2(start.y - center.y, start.x - center.x)},
                               {"EndAngle", std::atan2(end.y - center.y, end.x - center.x)}});
    } else if (ast.kind == "text") {
      const auto text_id = append_text(ast.value.value_or(""), ast.effects, ast.at, true);
      root["SymbolText"].push_back({{"ID", geometry_id},
                                    {"Depth", 0},
                                    {"FillColor", "000000FF"},
                                    {"Text", text_id}});
      return geometry_id;
    } else {
      Json curves = Json::array();
      for (std::size_t index = 1; index < ast.points.size(); ++index) {
        const std::string line_id = id();
        root["LineSegment2D"].push_back({{"ID", line_id},
                                         {"StartPoint", point_json(ast.points[index - 1U])},
                                         {"EndPoint", point_json(ast.points[index])}});
        curves.push_back(line_id);
      }
      root["Polycurve2D"].push_back({{"ID", geometry_id}, {"Curve", std::move(curves)}});
    }
    const std::string shape_id = id();
    root["SymbolShape"].push_back({{"ID", shape_id},
                                   {"FillColor", "00000000"},
                                   {"FillLineWidth", 1},
                                   {"FillStyle", disa_fill_style(ast.fill)},
                                   {"FillVisible", disa_fill_visible(ast.fill)},
                                   {"LineColor", "A00000FF"},
                                   {"LineStyle", ast.stroke && ast.stroke->type ? *ast.stroke->type : "Solid"},
                                   {"LineVisible", line_visible(ast.stroke)},
                                   {"LineWidth", line_width(ast.stroke)},
                                   {"Mirror", false},
                                   {"Shape", geometry_id}});
    return shape_id;
  };

  Json subparts = Json::array();
  for (const auto& unit : symbol.units) {
    Json subpart = {{"Name", unit.name}, {"Shapes", Json::array()}};
    for (const auto& graphic : unit.graphics) {
      subpart["Shapes"].push_back(append_symbol_shape(graphic));
    }
    for (const auto& pin : unit.pins) {
      const auto name_id = append_attribute("Pin Name", pin.name.value_or(""), pin.name_effects, pin.name_at, true);
      const auto number_id =
          append_attribute("Pin Number", pin.number.value_or(""), pin.number_effects, pin.number_at, true);
      const std::string pin_id = id();
      root["Pin"].push_back({{"ID", pin_id},
                             {"Attribute", Json::array()},
                             {"ElectricalType", disa_electrical_type(pin.electrical_type)},
                             {"Location", at_point_json(pin.at)},
                             {"PinColor", "880000FF"},
                             {"PinLength", pin.length.value_or(0.0)},
                             {"PinName", name_id},
                             {"PinNumber", number_id},
                             {"PinShape", disa_pin_shape(pin.graphic_style)},
                             {"PinVisible", pin.hidden != true},
                             {"Rotation", pin.at ? pin.at->rotation * kPi / 180.0 : 0.0}});
      subpart["Shapes"].push_back(pin_id);
    }
    subparts.push_back(std::move(subpart));
  }
  for (const auto& property : symbol.properties) {
    if (property.synthesized) continue;
    append_attribute(property.key, property.value, property.effects, property.at, property.hidden != true);
  }

  Json symbol_object = {{"ID", "s1"}, {"Name", symbol.name}, {"SubPart", std::move(subparts)}};
  if (symbol.disa_metadata) {
    if (symbol.disa_metadata->is_homogeneous) symbol_object["IsHomogeneous"] = *symbol.disa_metadata->is_homogeneous;
    if (symbol.disa_metadata->purpose) symbol_object["Purpose"] = *symbol.disa_metadata->purpose;
    if (symbol.disa_metadata->tolerance_is_zero || symbol.disa_metadata->tolerance_limits_value ||
        symbol.disa_metadata->tolerance_type) {
      Json tolerance = Json::object();
      if (symbol.disa_metadata->tolerance_is_zero) tolerance["IsZero"] = *symbol.disa_metadata->tolerance_is_zero;
      if (symbol.disa_metadata->tolerance_limits_value) {
        tolerance["LimitsValue"] = *symbol.disa_metadata->tolerance_limits_value;
      }
      if (symbol.disa_metadata->tolerance_type) tolerance["ToleranceType"] = *symbol.disa_metadata->tolerance_type;
      symbol_object["Tolerance"] = Json::array({std::move(tolerance)});
    }
  }
  root["Symbol"] = Json::array({std::move(symbol_object)});
  append_lossless_json(root, lossless_source);

  std::string text = root.dump(space > 0 ? space : -1);
  if (trailing_newline) text.push_back('\n');
  return text;
}

}  // namespace kicad_interop
