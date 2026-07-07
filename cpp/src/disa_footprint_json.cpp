#include "kicad_interop/footprint.hpp"

#include <nlohmann/json.hpp>

#include <exception>
#include <optional>
#include <string>
#include <utility>

namespace kicad_interop {
namespace {

using Json = nlohmann::json;

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;

FootprintDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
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
    } else if (ch == '"') {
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

const Json* array_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return nullptr;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_array() ? &*found : nullptr;
}

const Json* object_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return nullptr;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_object() ? &*found : nullptr;
}

std::optional<std::string> string_field(const Json& object, std::string_view key) {
  if (!object.is_object()) return std::nullopt;
  const auto found = object.find(std::string(key));
  return found != object.end() && found->is_string() ? std::optional<std::string>(found->get<std::string>())
                                                     : std::nullopt;
}

std::optional<std::string> uuid_field(const Json& object) {
  for (const auto key : {"uuid", "UUID", "Uuid"}) {
    const auto value = string_field(object, key);
    if (value && !value->empty()) return value;
  }
  return std::nullopt;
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
  } else if (const auto value = string_field(object, key)) {
    values.push_back(*value);
  }
  return values;
}

std::optional<LosslessSemanticSource> lossless_source_from_json(const Json& root, DisaFootprintPackage& package) {
  const auto found = root.find("KicadInteropLossless");
  if (found == root.end()) return std::nullopt;
  if (!found->is_object()) {
    package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_INVALID",
                                           "KicadInteropLossless must be a JSON object.",
                                           "$.KicadInteropLossless"));
    return std::nullopt;
  }
  const auto schema_version = string_field(*found, "schemaVersion");
  const auto format_id = string_field(*found, "formatId");
  const auto content = string_field(*found, "content");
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
      lossless_source->content.empty()) return;
  root["KicadInteropLossless"] = {
      {"schemaVersion", lossless_source->schema_version},
      {"formatId", lossless_source->format_id},
      {"content", lossless_source->content},
  };
}

void validate_lossless_extension(DisaFootprintPackage& package) {
  if (!package.lossless_source) return;
  const auto restored = footprint_ir_from_lossless_source(*package.lossless_source);
  if (!restored) return;
  const auto changes = diff_footprint_semantics(package.ir, *restored);
  if (changes.empty()) return;
  const auto& first = changes.front();
  package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_MISMATCH",
                                         "Lossless extension summary mismatch: changeCount=" +
                                             std::to_string(changes.size()) + " firstDifferencePath=" + first.path,
                                         "$.KicadInteropLossless"));
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_json(std::string_view source) {
  // DFOO JSON parser 抽取当前 footprint 路线可表达的对象集合。字段缺失不会在这里猜测补全，而是
  // 交给 IR 构造阶段通过引用校验决定是否 blocking；这样可以和 XML 路线共享同一套语义边界。
  DisaFootprintPackage package{.format_id = "disa-json-dfoo"};
  if (source.size() > kMaxDisaBytes) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DFOO exceeds max input size."));
    return package;
  }

  Json root;
  try {
    bool comments_ok = true;
    const auto stripped = strip_json_comments(source, comments_ok);
    if (!comments_ok) {
      package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DFOO contains unterminated block comment."));
      return package;
    }
    root = Json::parse(stripped);
  } catch (const std::exception& error) {
    package.diagnostics.push_back(blocking("INVALID_JSON", std::string("DISA JSON DFOO parse failed: ") + error.what()));
    return package;
  }
  if (!root.is_object()) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DFOO root must be an object."));
    return package;
  }

  package.lossless_source = lossless_source_from_json(root, package);
  DisaFootprintRecordSet records;
  if (const auto* footprints = array_field(root, "Footprint")) {
    for (const auto& item : *footprints) {
      records.footprints.push_back({.id = string_field(item, "ID").value_or("footprint"),
                                    .name = string_field(item, "Name").value_or("footprint"),
                                    .pads = string_array_field(item, "Pad"),
                                    .shapes = string_array_field(item, "Shapes")});
    }
  }
  if (records.footprints.empty()) {
    package.diagnostics.push_back(blocking("INVALID_JSON", "DISA JSON DFOO is missing Footprint array.", "$.Footprint"));
    return package;
  }

  if (const auto* rectangles = array_field(root, "Rectangle")) {
    for (const auto& item : *rectangles) {
      records.rectangles.push_back({.id = string_field(item, "ID").value_or(""),
                                    .position = point_field(item, "Position"),
                                    .width = number_field(item, "Width").value_or(0.0),
                                    .height = number_field(item, "Height").value_or(0.0),
                                    .rotation = number_field(item, "Rotation").value_or(0.0)});
    }
  }
  if (const auto* circles = array_field(root, "Circle2D")) {
    for (const auto& item : *circles) {
      records.circles.push_back({.id = string_field(item, "ID").value_or(""),
                                 .center = point_field(item, "CenterPoint"),
                                 .radius = number_field(item, "Radius").value_or(0.0)});
    }
  }
  if (const auto* arcs = array_field(root, "Arc2D")) {
    for (const auto& item : *arcs) {
      records.arcs.push_back({.id = string_field(item, "ID").value_or(""),
                              .center = point_field(item, "CenterPoint"),
                              .radius = number_field(item, "Radius").value_or(0.0),
                              .start_angle = number_field(item, "StartAngle").value_or(0.0),
                              .end_angle = number_field(item, "EndAngle").value_or(0.0)});
    }
  }
  if (const auto* segments = array_field(root, "LineSegment2D")) {
    for (const auto& item : *segments) {
      records.line_segments.push_back({.id = string_field(item, "ID").value_or(""),
                                       .start = point_field(item, "StartPoint"),
                                       .end = point_field(item, "EndPoint")});
    }
  }
  if (const auto* curves = array_field(root, "Polycurve2D")) {
    for (const auto& item : *curves) {
      records.polycurves.push_back({.id = string_field(item, "ID").value_or(""),
                                    .curves = string_array_field(item, "Curve")});
    }
  }
  if (const auto* polygons = array_field(root, "Polygon2D")) {
    for (const auto& item : *polygons) {
      records.polygons.push_back({.id = string_field(item, "ID").value_or(""),
                                  .outline = string_field(item, "Outline").value_or(""),
                                  .holes = string_array_field(item, "Hole")});
    }
  }
  if (const auto* texts = array_field(root, "Text2D")) {
    for (const auto& item : *texts) {
      records.texts.push_back({.id = string_field(item, "ID").value_or(""),
                               .uuid = uuid_field(item),
                               .text = string_field(item, "Text").value_or(""),
                               .at = {.x = point_field(item, "OriginPoint").x,
                                      .y = point_field(item, "OriginPoint").y,
                                      .rotation = number_field(item, "Rotation").value_or(0.0) * 180.0 / kPi},
                               .font_size = number_field(item, "FontSize").value_or(1.0)});
    }
  }
  if (const auto* attributes = array_field(root, "FootprintAttribute")) {
    for (const auto& item : *attributes) {
      records.attributes.push_back({.id = string_field(item, "ID").value_or(""),
                                    .uuid = uuid_field(item),
                                    .key = string_field(item, "Key").value_or(""),
                                    .value = string_field(item, "Value").value_or(""),
                                    .layer = string_field(item, "Layer").value_or(""),
                                    .text = string_field(item, "Text").value_or(""),
                                    .value_visible = bool_field(item, "ValueVisible").value_or(true)});
    }
  }
  if (const auto* lines = array_field(root, "FootprintLine")) {
    for (const auto& item : *lines) {
      records.lines.push_back({.id = string_field(item, "ID").value_or(""),
                               .uuid = uuid_field(item),
                               .layer = string_field(item, "Layer").value_or(""),
                               .shape = string_field(item, "Shape").value_or(""),
                               .width = number_field(item, "LineWidth").value_or(0.0)});
    }
  }
  if (const auto* regions = array_field(root, "FootprintRegion")) {
    for (const auto& item : *regions) {
      records.regions.push_back({.id = string_field(item, "ID").value_or(""),
                                 .uuid = uuid_field(item),
                                 .layer = string_field(item, "Layer").value_or(""),
                                 .region_type = string_field(item, "RegionType").value_or(""),
                                 .shape = string_field(item, "Shape").value_or("")});
    }
  }
  if (const auto* pads = array_field(root, "Pad")) {
    for (const auto& item : *pads) {
      records.pads.push_back({.id = string_field(item, "ID").value_or(""),
                              .uuid = uuid_field(item),
                              .location = point_field(item, "Location"),
                              .number = string_field(item, "PadNumber").value_or(""),
                              .pad_stack = string_field(item, "PadStack").value_or(""),
                              .rotation = number_field(item, "Rotation").value_or(0.0)});
    }
  }
  if (const auto* stacks = array_field(root, "PadStack")) {
    for (const auto& item : *stacks) {
      DisaPadStackRecord stack{.id = string_field(item, "ID").value_or(""),
                               .name = string_field(item, "Name").value_or(""),
                               .pad_stack_type = string_field(item, "PadStackType").value_or("")};
      if (const auto* layer_shapes = array_field(item, "LayerPadShape")) {
        for (const auto& shape : *layer_shapes) {
          stack.layer_pad_shapes.push_back({.layer = string_field(shape, "Layer").value_or(""),
                                            .regular_pad = string_field(shape, "RegularPad").value_or("")});
        }
      }
      if (const auto* drill = object_field(item, "Drill")) {
        stack.drill = DisaDrillRecord{.hole_shape = string_field(*drill, "HoleShape").value_or(""),
                                      .plated = bool_field(*drill, "Plated").value_or(true)};
      }
      records.pad_stacks.push_back(std::move(stack));
    }
  }
  if (const auto* shapes = array_field(root, "PadShape")) {
    for (const auto& item : *shapes) {
      records.pad_shapes.push_back({.id = string_field(item, "ID").value_or(""),
                                    .shapes = string_array_field(item, "Shape")});
    }
  }

  package.ir = footprint_package_from_disa_records(records, package.diagnostics);
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_footprint_package_json(const FootprintPackageIR& package, int space,
                                                  bool trailing_newline,
                                                  const std::optional<LosslessSemanticSource>& lossless_source) {
  // DFOO 明文字段按 BUSPCI 子集输出，KiCad 原生输入的完整 source-preserving 内容放在
  // KicadInteropLossless 扩展里。这样 PC 侧能检查基础 DFOO 投影，同时回写 KiCad 时不会丢掉未建模节点。
  Json root = Json::object();
  root["Footprint"] = Json::array();
  root["Pad"] = Json::array();
  root["PadStack"] = Json::array();
  root["PadShape"] = Json::array({{{"ID", "shape1"}, {"Shape", Json::array({"rect1"})}}});
  root["Rectangle"] = Json::array({{{"ID", "rect1"}, {"Position", {{"X", 0.0}, {"Y", 0.0}}},
                                    {"Rotation", 0.0}, {"Width", 0.0}, {"Height", 0.0}}});
  root["FootprintLine"] = Json::array();
  root["Polycurve2D"] = Json::array();
  root["LineSegment2D"] = Json::array();
  root["FootprintAttribute"] = Json::array();
  root["Text2D"] = Json::array();

  if (!package.footprints.empty() && !package.footprints.front().pads.empty()) {
    const auto& pad0 = package.footprints.front().pads.front();
    root["Rectangle"][0]["Width"] = pad0.size.x;
    root["Rectangle"][0]["Height"] = pad0.size.y;
  }
  for (const auto& footprint : package.footprints) {
    Json fp = {{"ID", footprint.id.empty() ? "fp1" : footprint.id}, {"Name", footprint.name},
               {"Pad", Json::array()}, {"Shapes", Json::array()}, {"Purpose", "Component"}};
    std::size_t line_index = 1;
    for (const auto& pad : footprint.pads) {
      const std::string stack_id = pad.layers.empty() || pad.layers.front().rfind("F.", 0) != 0 ? "bottom" : "top";
      root["Pad"].push_back({{"ID", pad.id}, {"Location", {{"X", pad.at.x}, {"Y", pad.at.y}}},
                             {"PadNumber", pad.number}, {"PadStack", stack_id}, {"Rotation", pad.at.rotation * kPi / 180.0}});
      fp["Pad"].push_back(pad.id);
    }
    for (const auto& line : footprint.lines) {
      const std::string segment_id = "seg" + std::to_string(line_index);
      const std::string curve_id = "curve" + std::to_string(line_index);
      const std::string line_id = line.id.empty() ? "line" + std::to_string(line_index) : line.id;
      root["LineSegment2D"].push_back({{"ID", segment_id}, {"StartPoint", {{"X", line.start.x}, {"Y", line.start.y}}},
                                       {"EndPoint", {{"X", line.end.x}, {"Y", line.end.y}}}});
      root["Polycurve2D"].push_back({{"ID", curve_id}, {"Curve", Json::array({segment_id})}});
      root["FootprintLine"].push_back({{"ID", line_id}, {"Layer", line.layer == "F.Fab" ? "TopAssemblyLayer" : "TopSilkscreenLayer"},
                                       {"LineWidth", line.width}, {"Shape", curve_id}});
      fp["Shapes"].push_back(line_id);
      ++line_index;
    }
    std::size_t attr_index = 1;
    for (const auto& attribute : footprint.attributes) {
      const std::string id = attribute.id.empty() ? "attr" + std::to_string(attr_index) : attribute.id;
      const std::string text_id = "text" + std::to_string(attr_index);
      root["Text2D"].push_back({{"ID", text_id}, {"Text", attribute.text.value},
                                {"OriginPoint", {{"X", attribute.text.at.x}, {"Y", attribute.text.at.y}}},
                                {"Rotation", attribute.text.at.rotation * kPi / 180.0},
                                {"FontSize", attribute.text.font_size}});
      root["FootprintAttribute"].push_back({{"ID", id}, {"Layer", "TopSilkscreenLayer"}, {"Key", attribute.key},
                                            {"Text", text_id}, {"Value", attribute.value},
                                            {"ValueVisible", attribute.value_visible}});
      fp["Shapes"].push_back(id);
      ++attr_index;
    }
    root["Footprint"].push_back(std::move(fp));
  }
  root["PadStack"] = Json::array({
      {{"ID", "top"}, {"LayerPadShape", Json::array({{{"Layer", "TopLayer"}, {"RegularPad", "shape1"}},
                                                      {{"Layer", "TopSolderMaskLayer"}, {"RegularPad", "shape1"}},
                                                      {{"Layer", "TopPasteMaskLayer"}, {"RegularPad", "shape1"}}})}},
      {{"ID", "bottom"}, {"LayerPadShape", Json::array({{{"Layer", "BottomLayer"}, {"RegularPad", "shape1"}},
                                                         {{"Layer", "BottomSolderMaskLayer"}, {"RegularPad", "shape1"}},
                                                         {{"Layer", "BottomPasteMaskLayer"}, {"RegularPad", "shape1"}}})}},
  });
  append_lossless_json(root, lossless_source);
  std::string text = root.dump(space > 0 ? space : -1);
  if (trailing_newline) text.push_back('\n');
  return text;
}

}  // namespace kicad_interop
