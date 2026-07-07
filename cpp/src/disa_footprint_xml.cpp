#include "kicad_interop/footprint.hpp"

#include <pugixml.hpp>

#include <exception>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace kicad_interop {
namespace {

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;
constexpr std::string_view kDisaFootprintXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";

FootprintDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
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
  // DISA XML 来自外部文件，解析前拒绝 DOCTYPE 和处理指令，避免实体展开、外部实体或隐藏处理指令
  // 进入 pugixml。注释本身允许存在，但必须先剥离后再检查剩余控制结构。
  bool comments_ok = true;
  auto no_comments = strip_xml_comments(source, comments_ok);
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

std::optional<std::string> uuid_child(pugi::xml_node node) {
  for (const auto tag : {"uuid", "UUID", "Uuid"}) {
    const auto value = text_child(node, tag);
    if (value && !value->empty()) return value;
  }
  return std::nullopt;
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

std::optional<LosslessSemanticSource> lossless_source_from_xml(pugi::xml_node root, DisaFootprintPackage& package) {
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
  return append_text(parent, tag, std::string_view(value ? "true" : "false"));
}

void append_point(pugi::xml_node parent, const char* tag, const KicadPoint& point) {
  auto node = parent.append_child(tag);
  append_text(node, "X", point.x);
  append_text(node, "Y", point.y);
}

void append_lossless_xml(pugi::xml_node root, const std::optional<LosslessSemanticSource>& lossless_source) {
  if (!lossless_source || lossless_source->schema_version.empty() || lossless_source->format_id.empty() ||
      lossless_source->content.empty()) return;
  auto node = root.append_child("KicadInteropLossless");
  append_text(node, "SchemaVersion", lossless_source->schema_version);
  append_text(node, "FormatId", lossless_source->format_id);
  append_text(node, "Content", lossless_source->content);
}

void validate_lossless_extension(DisaFootprintPackage& package) {
  if (!package.lossless_source) return;
  const auto restored = footprint_ir_from_lossless_source(*package.lossless_source);
  if (!restored) return;
  const auto changes = diff_footprint_semantics(package.ir, *restored);
  if (changes.empty()) return;
  package.diagnostics.push_back(blocking("LOSSLESS_EXTENSION_MISMATCH",
                                         "Lossless extension summary mismatch: changeCount=" +
                                             std::to_string(changes.size()),
                                         "$.KicadInteropLossless"));
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source) {
  // XML 与 JSON parser 最终都落到 DisaFootprintRecordSet，再由 footprint_ir.cpp 做统一引用校验。
  // 这里保持输入安全、命名空间和基础记录抽取职责，不把未知几何静默翻译成近似 KiCad 图元。
  DisaFootprintPackage package{.format_id = "disa-xml-dfoo"};
  if (source.size() > kMaxDisaBytes || has_unsafe_xml_construct(source)) {
    package.diagnostics.push_back(blocking("XML_UNSAFE_CONSTRUCT", "DISA XML DFOO contains unsafe or oversized XML."));
    return package;
  }
  const std::string source_text(source);
  pugi::xml_document document;
  const auto parsed = document.load_string(source_text.c_str(), pugi::parse_default);
  if (!parsed) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", std::string("DISA XML DFOO parse failed: ") + parsed.description()));
    return package;
  }
  const auto root = document.child("root");
  if (!root || std::string(root.attribute("xmlns").value()) != std::string(kDisaFootprintXmlNamespace)) {
    package.diagnostics.push_back(blocking("XML_NAMESPACE_MISMATCH", "DISA XML DFOO namespace does not match."));
    return package;
  }
  package.lossless_source = lossless_source_from_xml(root, package);

  DisaFootprintRecordSet records;
  for (auto node : root.children("Footprint")) {
    DisaFootprintRecord fp{.id = text_child(node, "ID").value_or("footprint"),
                           .name = text_child(node, "Name").value_or("footprint")};
    for (auto pad : node.children("Pad")) fp.pads.push_back(pad.child_value());
    for (auto shape : node.children("Shapes")) fp.shapes.push_back(shape.child_value());
    records.footprints.push_back(std::move(fp));
  }
  if (records.footprints.empty()) {
    package.diagnostics.push_back(blocking("XML_MALFORMED", "DISA XML DFOO is missing Footprint records.", "$.Footprint"));
    return package;
  }
  for (auto node : root.children("Rectangle")) {
    records.rectangles.push_back({.id = text_child(node, "ID").value_or(""),
                                  .position = point_child(node, "Position"),
                                  .width = number_child(node, "Width").value_or(0.0),
                                  .height = number_child(node, "Height").value_or(0.0),
                                  .rotation = number_child(node, "Rotation").value_or(0.0)});
  }
  for (auto node : root.children("Circle2D")) {
    records.circles.push_back({.id = text_child(node, "ID").value_or(""),
                               .center = point_child(node, "CenterPoint"),
                               .radius = number_child(node, "Radius").value_or(0.0)});
  }
  for (auto node : root.children("Arc2D")) {
    records.arcs.push_back({.id = text_child(node, "ID").value_or(""),
                            .center = point_child(node, "CenterPoint"),
                            .radius = number_child(node, "Radius").value_or(0.0),
                            .start_angle = number_child(node, "StartAngle").value_or(0.0),
                            .end_angle = number_child(node, "EndAngle").value_or(0.0)});
  }
  for (auto node : root.children("LineSegment2D")) {
    records.line_segments.push_back({.id = text_child(node, "ID").value_or(""),
                                     .start = point_child(node, "StartPoint"),
                                     .end = point_child(node, "EndPoint")});
  }
  for (auto node : root.children("Polycurve2D")) {
    DisaPolycurveRecord curve{.id = text_child(node, "ID").value_or("")};
    for (auto item : node.children("Curve")) curve.curves.push_back(item.child_value());
    records.polycurves.push_back(std::move(curve));
  }
  for (auto node : root.children("Polygon2D")) {
    DisaPolygonRecord polygon{.id = text_child(node, "ID").value_or(""),
                              .outline = text_child(node, "Outline").value_or("")};
    for (auto item : node.children("Hole")) polygon.holes.push_back(item.child_value());
    records.polygons.push_back(std::move(polygon));
  }
  for (auto node : root.children("Text2D")) {
    const auto origin = point_child(node, "OriginPoint");
    records.texts.push_back({.id = text_child(node, "ID").value_or(""),
                             .uuid = uuid_child(node),
                             .text = text_child(node, "Text").value_or(""),
                             .at = {.x = origin.x, .y = origin.y,
                                    .rotation = number_child(node, "Rotation").value_or(0.0) * 180.0 / kPi},
                             .font_size = number_child(node, "FontSize").value_or(1.0)});
  }
  for (auto node : root.children("FootprintAttribute")) {
    records.attributes.push_back({.id = text_child(node, "ID").value_or(""),
                                  .uuid = uuid_child(node),
                                  .key = text_child(node, "Key").value_or(""),
                                  .value = text_child(node, "Value").value_or(""),
                                  .layer = text_child(node, "Layer").value_or(""),
                                  .text = text_child(node, "Text").value_or(""),
                                  .value_visible = bool_child(node, "ValueVisible").value_or(true)});
  }
  for (auto node : root.children("FootprintLine")) {
    records.lines.push_back({.id = text_child(node, "ID").value_or(""),
                             .uuid = uuid_child(node),
                             .layer = text_child(node, "Layer").value_or(""),
                             .shape = text_child(node, "Shape").value_or(""),
                             .width = number_child(node, "LineWidth").value_or(0.0)});
  }
  for (auto node : root.children("FootprintRegion")) {
    records.regions.push_back({.id = text_child(node, "ID").value_or(""),
                               .uuid = uuid_child(node),
                               .layer = text_child(node, "Layer").value_or(""),
                               .region_type = text_child(node, "RegionType").value_or(""),
                               .shape = text_child(node, "Shape").value_or("")});
  }
  for (auto node : root.children("Pad")) {
    records.pads.push_back({.id = text_child(node, "ID").value_or(""),
                            .uuid = uuid_child(node),
                            .location = point_child(node, "Location"),
                            .number = text_child(node, "PadNumber").value_or(""),
                            .pad_stack = text_child(node, "PadStack").value_or(""),
                            .rotation = number_child(node, "Rotation").value_or(0.0)});
  }
  for (auto node : root.children("PadStack")) {
    DisaPadStackRecord stack{.id = text_child(node, "ID").value_or(""),
                             .name = text_child(node, "Name").value_or(""),
                             .pad_stack_type = text_child(node, "PadStackType").value_or("")};
    for (auto layer_shape : node.children("LayerPadShape")) {
      stack.layer_pad_shapes.push_back({.layer = text_child(layer_shape, "Layer").value_or(""),
                                        .regular_pad = text_child(layer_shape, "RegularPad").value_or("")});
    }
    if (const auto drill = node.child("Drill")) {
      stack.drill = DisaDrillRecord{.hole_shape = text_child(drill, "HoleShape").value_or(""),
                                    .plated = bool_child(drill, "Plated").value_or(true)};
    }
    records.pad_stacks.push_back(std::move(stack));
  }
  for (auto node : root.children("PadShape")) {
    DisaPadShapeRecord shape{.id = text_child(node, "ID").value_or("")};
    for (auto item : node.children("Shape")) shape.shapes.push_back(item.child_value());
    records.pad_shapes.push_back(std::move(shape));
  }
  package.ir = footprint_package_from_disa_records(records, package.diagnostics);
  validate_lossless_extension(package);
  return package;
}

std::string serialize_disa_footprint_package_xml(const FootprintPackageIR& package, bool trailing_newline,
                                                 const std::optional<LosslessSemanticSource>& lossless_source) {
  // XML serializer 与 JSON serializer 使用同一套 BUSPCI 子集：单一矩形 PadShape、top/bottom PadStack、
  // 线段 polycurve 和可见属性文本。超出子集的 KiCad 源信息依赖 lossless 扩展保护，避免被简化字段覆盖。
  pugi::xml_document document;
  auto declaration = document.prepend_child(pugi::node_declaration);
  declaration.append_attribute("version") = "1.0";
  auto root = document.append_child("root");
  root.append_attribute("xmlns") = kDisaFootprintXmlNamespace.data();
  const auto& footprints = package.footprints;
  KicadPoint pad_size{};
  if (!footprints.empty() && !footprints.front().pads.empty()) pad_size = footprints.front().pads.front().size;

  auto rect = root.append_child("Rectangle");
  append_text(rect, "ID", "rect1");
  append_text(rect, "Height", pad_size.y);
  append_point(rect, "Position", {});
  append_text(rect, "Rotation", 0.0);
  append_text(rect, "Width", pad_size.x);
  auto pad_shape = root.append_child("PadShape");
  append_text(pad_shape, "ID", "shape1");
  append_text(pad_shape, "Shape", "rect1");

  for (const auto& footprint : footprints) {
    auto fp = root.append_child("Footprint");
    append_text(fp, "ID", footprint.id.empty() ? "fp1" : footprint.id);
    append_text(fp, "Name", footprint.name);
    for (const auto& pad : footprint.pads) append_text(fp, "Pad", pad.id);
    std::size_t line_index = 1;
    for (const auto& line : footprint.lines) {
      const std::string segment_id = "seg" + std::to_string(line_index);
      const std::string curve_id = "curve" + std::to_string(line_index);
      const std::string line_id = line.id.empty() ? "line" + std::to_string(line_index) : line.id;
      append_text(fp, "Shapes", line_id);
      auto segment = root.append_child("LineSegment2D");
      append_text(segment, "ID", segment_id);
      append_point(segment, "StartPoint", line.start);
      append_point(segment, "EndPoint", line.end);
      auto curve = root.append_child("Polycurve2D");
      append_text(curve, "ID", curve_id);
      append_text(curve, "Curve", segment_id);
      auto line_node = root.append_child("FootprintLine");
      append_text(line_node, "ID", line_id);
      append_text(line_node, "Layer", line.layer == "F.Fab" ? "TopAssemblyLayer" : "TopSilkscreenLayer");
      append_text(line_node, "LineWidth", line.width);
      append_text(line_node, "Shape", curve_id);
      ++line_index;
    }
    std::size_t attr_index = 1;
    for (const auto& attr : footprint.attributes) {
      const std::string id = attr.id.empty() ? "attr" + std::to_string(attr_index) : attr.id;
      const std::string text_id = "text" + std::to_string(attr_index);
      append_text(fp, "Shapes", id);
      auto text = root.append_child("Text2D");
      append_text(text, "ID", text_id);
      append_text(text, "FontSize", attr.text.font_size);
      append_point(text, "OriginPoint", {.x = attr.text.at.x, .y = attr.text.at.y});
      append_text(text, "Rotation", attr.text.at.rotation * kPi / 180.0);
      append_text(text, "Text", attr.text.value);
      auto node = root.append_child("FootprintAttribute");
      append_text(node, "ID", id);
      append_text(node, "Layer", "TopSilkscreenLayer");
      append_text(node, "Key", attr.key);
      append_text(node, "Text", text_id);
      append_text(node, "Value", attr.value);
      append_text(node, "ValueVisible", attr.value_visible);
      ++attr_index;
    }
  }
  for (const auto& footprint : footprints) {
    for (const auto& pad : footprint.pads) {
      const std::string stack_id = pad.layers.empty() || pad.layers.front().rfind("F.", 0) != 0 ? "bottom" : "top";
      auto node = root.append_child("Pad");
      append_text(node, "ID", pad.id);
      append_point(node, "Location", {.x = pad.at.x, .y = pad.at.y});
      append_text(node, "PadNumber", pad.number);
      append_text(node, "PadStack", stack_id);
      append_text(node, "Rotation", pad.at.rotation * kPi / 180.0);
    }
  }
  for (const auto& stack_id : {"top", "bottom"}) {
    auto stack = root.append_child("PadStack");
    append_text(stack, "ID", stack_id);
    const bool top = std::string_view(stack_id) == "top";
    for (const auto layer : {top ? "TopLayer" : "BottomLayer",
                             top ? "TopSolderMaskLayer" : "BottomSolderMaskLayer",
                             top ? "TopPasteMaskLayer" : "BottomPasteMaskLayer"}) {
      auto layer_shape = stack.append_child("LayerPadShape");
      append_text(layer_shape, "Layer", layer);
      append_text(layer_shape, "RegularPad", "shape1");
    }
  }
  append_lossless_xml(root, lossless_source);
  std::ostringstream out;
  document.save(out, "  ");
  return apply_trailing_newline_policy(out.str(), trailing_newline);
}

}  // namespace kicad_interop
