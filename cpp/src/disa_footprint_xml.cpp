#include "disa_converter/footprint.hpp"

#include <pugixml.hpp>

#include <exception>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string>
#include <utility>

namespace disa_converter {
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

Point2D point_child(pugi::xml_node node, const char* tag) {
  const auto point = node.child(tag);
  return point ? Point2D{.x = number_child(point, "X").value_or(0.0),
                            .y = number_child(point, "Y").value_or(0.0)}
               : Point2D{};
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source) {
  // XML 与 JSON parser 最终都落到 DisaFootprintRecordSet，再由 footprint_ir.cpp 做统一引用校验。
  // 这里只负责输入安全、命名空间和基础记录抽取；未知几何由 IR 投影阶段显式诊断。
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
  return package;
}


}  // namespace disa_converter
