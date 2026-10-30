#include "disa_converter/disa.hpp"

#include "disa_symbol_common.hpp"
#include "disa_parse_internal.hpp"
#include "disa_xml_document.hpp"
#include "disa_standard.hpp"
#include "disa_compatibility.hpp"
#include "disa_semantic_properties.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_font_geometry.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace disa_converter {
namespace {

using detail::DisaXmlDocument;

struct Object {
  std::string type;
  std::size_t node = 0U;
  std::string id;
};

struct Reference {
  std::size_t field = 0U;
  std::vector<std::string_view> allowed;
};

bool supported(std::string_view type) {
  return detail::standard_object_supported(type, false);
}

std::string node_text(const DisaXmlDocument& document, std::size_t node) {
  std::string result;
  for (const auto child : document.nodes[node].children) {
    const auto type = document.nodes[child].type;
    if (type == detail::DisaXmlNodeType::Text || type == detail::DisaXmlNodeType::CData)
      result += document.nodes[child].text;
  }
  return result;
}

std::vector<std::string> child_texts(const DisaXmlDocument& document, std::size_t parent, std::string_view name) {
  std::vector<std::string> result;
  for (const auto child : detail::disa_xml_children(document, parent, name)) result.push_back(node_text(document, child));
  return result;
}

Point2D point(const DisaXmlDocument& document, std::size_t parent, std::string_view name) {
  const auto groups = detail::disa_xml_children(document, parent, name);
  if (groups.empty()) return {};
  return {.x = detail::disa_xml_number(document, groups.front(), "X").value_or(0.0),
          .y = detail::disa_xml_number(document, groups.front(), "Y").value_or(0.0)};
}

std::optional<std::string> attribute(const detail::DisaXmlNode& node, std::string_view name) {
  const auto found = std::find_if(node.attributes.begin(), node.attributes.end(),
                                  [name](const auto& item) { return item.name == name; });
  return found == node.attributes.end() ? std::nullopt : std::optional<std::string>(found->value);
}

void block(DisaSymbolPackage& package, std::string code, std::string message, std::string path = {}) {
  const auto duplicate = std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& item) {
    return item.code == code && item.path == path;
  });
  if (!duplicate) package.diagnostics.push_back({"blocking", std::move(code), std::move(message), std::move(path)});
}

void append_refs(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                 std::initializer_list<std::string_view> allowed, std::vector<Reference>& result) {
  for (const auto child : detail::disa_xml_children(document, node, field))
    result.push_back({child, {allowed.begin(), allowed.end()}});
}

void append_nested_refs(const DisaXmlDocument& document, std::size_t node, std::string_view group,
                        std::string_view field, std::initializer_list<std::string_view> allowed,
                        std::vector<Reference>& result) {
  for (const auto child : detail::disa_xml_children(document, node, group))
    append_refs(document, child, field, allowed, result);
}

std::vector<Reference> references(const DisaXmlDocument& document, const Object& object) {
  std::vector<Reference> result;
  if (object.type == "Symbol")
    append_nested_refs(document, object.node, "SubPart", "Shapes",
                       {"Pin", "SymbolShape", "SymbolText", "Text2D", "SymbolAttribute", "SymbolAttachment"}, result);
  else if (object.type == "Pin") {
    append_refs(document, object.node, "PinName", {"SymbolAttribute"}, result);
    append_refs(document, object.node, "PinNumber", {"SymbolAttribute"}, result);
    append_refs(document, object.node, "Attribute", {"SymbolAttribute"}, result);
  } else if (object.type == "SymbolAttribute") append_refs(document, object.node, "Text", {"Text2D"}, result);
  else if (object.type == "SymbolAttachment") append_refs(document, object.node, "Board", {"Rectangle"}, result);
  else if (object.type == "Text2D") append_refs(document, object.node, "FontDefinition", {"FontDefinition"}, result);
  else if (object.type == "SymbolText") append_refs(document, object.node, "Text", {"Text2D"}, result);
  else if (object.type == "SymbolShape")
    append_refs(document, object.node, "Shape",
                {"Rectangle", "Circle2D", "Ellipse2D", "LineSegment2D", "Polycurve2D", "Arc2D", "BezierCurve2D",
                 "EllipticArc2D", "NGON"}, result);
  else if (object.type == "Polycurve2D")
    append_refs(document, object.node, "Curve",
                {"LineSegment2D", "Arc2D", "EllipticArc2D", "BezierCurve2D", "Polycurve2D"}, result);
  return result;
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source) {
  return detail::parse_disa_symbol_package_document(detail::parse_disa_xml_document(
      source, {.max_bytes = detail::kMaxDisaSymbolPackageBytes}));
}

DisaSymbolPackage detail::parse_disa_symbol_package_document(DisaXmlDocument owner,
                                                             SymbolLibraryIR* projected_library,
                                                             std::size_t max_curve_segments) {
  DisaSymbolPackage package{.format_id = "disa-xml-dsym"};
  auto* document = &owner;
  if (projected_library) *projected_library = {};
  if (document->diagnostics.empty()) detail::normalize_disa_namespace(*document);
  if (document->diagnostics.empty()) detail::normalize_disa_identifiers(*document);
  for (const auto& diagnostic : document->diagnostics)
    package.diagnostics.push_back({diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.path});
  if (!document->diagnostics.empty() || !document->root_index) return package;
  const auto root = *document->root_index;
  const auto root_namespace = attribute(document->nodes[root], "xmlns");
  if (document->nodes[root].name != "root" || root_namespace != kDisaSymbolPackageXmlNamespace) {
    block(package, "XML_NAMESPACE_MISMATCH", "XML root or namespace is not a native DISA symbol package.",
         document->nodes[root].path);
    return package;
  }

  std::vector<Object> objects;
  for (const auto& d : detail::validate_standard_cycles(*document, "Symbol"))
    package.diagnostics.push_back({d.severity, d.code, d.message, d.path});
  std::unordered_map<std::string, std::size_t> ids;
  std::unordered_set<std::size_t> duplicate_objects;
  for (const auto node : document->nodes[root].children) {
    if (document->nodes[node].type != detail::DisaXmlNodeType::Element) continue;
    Object object{document->nodes[node].name, node, detail::disa_xml_text(*document, node, "ID").value_or("")};
    const auto index = objects.size();
    if (supported(object.type) && object.id.empty())
      block(package, "XML_MALFORMED", "Supported DISA object requires a non-empty ID.",
           document->nodes[node].path + ".ID[0]");
    if (!object.id.empty()) {
      const auto [found, inserted] = ids.emplace(object.id, index);
      if (!inserted) {
        duplicate_objects.insert(found->second);
        duplicate_objects.insert(index);
        block(package, "DUPLICATE_DISA_ID", "DISA object ID is duplicated: " + object.id,
             document->nodes[node].path + ".ID[0]");
      }
    }
    objects.push_back(std::move(object));
  }

  std::unordered_set<std::size_t> active;
  std::deque<std::size_t> pending;
  for (std::size_t index = 0; index < objects.size(); ++index) {
    if (objects[index].type == "Symbol") {
      active.insert(index);
      pending.push_back(index);
      if (detail::disa_xml_children(*document, objects[index].node, "SubPart").empty()) {
        for (std::size_t other = 0; other < objects.size(); ++other) {
          if (supported(objects[other].type) && active.insert(other).second) pending.push_back(other);
          else if (!supported(objects[other].type))
            block(package, "UNSUPPORTED_DISA_OBJECT_TYPE", "隐式子部件包含未支持对象: " + objects[other].type,
                  document->nodes[objects[other].node].path);
        }
      }
    }
  }
  if (pending.empty()) block(package, "MISSING_ACTIVE_ROOT", "XML contains no native DISA Symbol object.",
                            document->nodes[root].path);
  while (!pending.empty()) {
    const auto source_index = pending.front();
    pending.pop_front();
    for (const auto& reference : references(*document, objects[source_index])) {
      const auto value = node_text(*document, reference.field);
      const auto found = ids.find(value);
      if (found == ids.end()) {
        block(package, "MISSING_OBJECT_REFERENCE", "DISA reference target is missing: " + value,
             document->nodes[reference.field].path);
        continue;
      }
      const auto& target = objects[found->second];
      if (std::find(reference.allowed.begin(), reference.allowed.end(), target.type) == reference.allowed.end()) {
        block(package, "UNSUPPORTED_DISA_OBJECT_TYPE", "DISA reference targets unsupported object type " + target.type + '.',
             document->nodes[reference.field].path);
        continue;
      }
      if (active.insert(found->second).second) pending.push_back(found->second);
    }
  }

  detail::DisaEmbeddedFonts embedded_fonts(*document);
  std::size_t font_work = detail::kGeometryMaxWork;
  std::unordered_set<std::string> active_texts;
  for (const auto index : active) if (objects[index].type == "Text2D") active_texts.insert(objects[index].id);
  for (std::size_t index = 0; index < objects.size(); ++index) {
    const auto& object = objects[index];
    if (!supported(object.type) || object.id.empty() || duplicate_objects.contains(index)) continue;
    if (!active.contains(index)) continue;
    const bool embedded = object.type == "Text2D" ? embedded_fonts.matches(object.node) :
        object.type == "FontDefinition" && embedded_fonts.covers_font(object.node, active_texts);
    for (const auto& d : detail::validate_standard_object(*document, object.node, false, false, embedded))
      package.diagnostics.push_back({d.severity, d.code, d.message, d.path});
    const auto node = object.node;
    const auto& id = object.id;
    if (object.type == "SymbolAttribute") package.attributes.push_back({
        .id = id, .key = detail::disa_xml_text(*document, node, "Key").value_or(""),
        .value = detail::disa_xml_text(*document, node, "Value").value_or(""),
        .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
        .value_visible = detail::disa_xml_bool(*document, node, "ValueVisible").value_or(true),
        .fill_color = detail::disa_color(*document, node, "FillColor")});
    else if (object.type == "FontDefinition") package.font_definitions.push_back({
        .id = id, .align = detail::disa_xml_text(*document, node, "Align").value_or(""),
        .font_family = detail::disa_xml_text(*document, node, "FontFamily").value_or(""),
        .italic = detail::disa_xml_bool(*document, node, "Italic"),
        .weight = detail::disa_xml_number(*document, node, "Weight"),
        .width = detail::disa_xml_number(*document, node, "Width")});
    else if (object.type == "Text2D") {
      package.texts.push_back({
        .id = id, .font_definition = detail::disa_xml_text(*document, node, "FontDefinition").value_or(""),
        .font_size = detail::disa_xml_number(*document, node, "FontSize"), .origin = point(*document, node, "OriginPoint"),
        .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0),
        .text = detail::disa_xml_text(*document, node, "Text").value_or("")});
      if (embedded) try {
        package.texts.back().glyphs = std::make_shared<const std::vector<std::vector<Point2D>>>(
            embedded_fonts.project(node, max_curve_segments, font_work).polygons);
        package.diagnostics.push_back({"warning", "EMBEDDED_FONT_OUTLINED",
            "匹配的内嵌字形按实际填充面输出；曲线轮廓误差不超过0.001mm，原文与字体参数保留", document->nodes[node].path});
      }
      catch (const detail::GeometryResourceLimit& error) { block(package, "RESOURCE_LIMIT_EXCEEDED", error.what(), document->nodes[node].path); }
      catch (const detail::GeometryPrecisionLimit& error) { block(package, "TARGET_PRECISION_LIMIT", error.what(), document->nodes[node].path); }
      catch (const detail::GeometryUnsupported& error) { block(package, "TARGET_SEMANTICS_UNCONFIRMED", error.what(), document->nodes[node].path); }
      catch (const std::exception& error) { block(package, "INVALID_DISA_GEOMETRY", error.what(), document->nodes[node].path); }
    }
    else if (object.type == "SymbolText") package.symbol_texts.push_back(
        {.id = id, .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
         .fill_color = detail::disa_color(*document, node, "FillColor")});
    else if (object.type == "Rectangle") package.rectangles.push_back(
        {.id = id, .position = point(*document, node, "Position"),
         .width = detail::disa_xml_number(*document, node, "Width").value_or(0.0),
         .height = detail::disa_xml_number(*document, node, "Height").value_or(0.0),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0),
         .chamfer_x = detail::compatible_rectangle_chamfer(*document, node, "ChamferX"),
         .chamfer_y = detail::compatible_rectangle_chamfer(*document, node, "ChamferY"),
         .corners = detail::read_rectangle_corners(*document, node)});
    else if (object.type == "LineSegment2D") package.line_segments.push_back(
        {.id = id, .start = point(*document, node, "StartPoint"), .end = point(*document, node, "EndPoint")});
    else if (object.type == "Polycurve2D") package.polycurves.push_back(
        {.id = id, .curves = child_texts(*document, node, "Curve")});
    else if (object.type == "BezierCurve2D") {
      DisaSymbolBezierRecord curve{.id = id};
      for (const auto control : detail::disa_xml_children(*document, node, "ControlPoint"))
        curve.points.push_back({detail::disa_xml_number(*document, control, "X").value_or(0),
                                detail::disa_xml_number(*document, control, "Y").value_or(0)});
      package.beziers.push_back(std::move(curve));
    }
    else if (object.type == "Circle2D") package.circles.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0)});
    else if (object.type == "Ellipse2D") package.ellipses.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius_x = detail::disa_xml_number(*document, node, "RadiusX").value_or(0.0),
         .radius_y = detail::disa_xml_number(*document, node, "RadiusY").value_or(0.0),
         .axis_x = detail::disa_xml_children(*document, node, "AxisX").empty()
                       ? Point2D{1.0, 0.0} : point(*document, node, "AxisX")});
    else if (object.type == "Arc2D") package.arcs.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0),
         .start_angle = detail::disa_xml_number(*document, node, "StartAngle").value_or(0.0),
         .end_angle = detail::disa_xml_number(*document, node, "EndAngle").value_or(0.0)});
    else if (object.type == "EllipticArc2D") package.elliptic_arcs.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius_x = detail::disa_xml_number(*document, node, "RadiusX").value_or(0.0),
         .radius_y = detail::disa_xml_number(*document, node, "RadiusY").value_or(0.0),
         .axis_x = detail::disa_xml_children(*document, node, "AxisX").empty()
                       ? Point2D{1.0, 0.0} : point(*document, node, "AxisX"),
         .start_angle = detail::disa_xml_number(*document, node, "StartAngle").value_or(0.0),
         .end_angle = detail::disa_xml_number(*document, node, "EndAngle").value_or(0.0)});
    else if (object.type == "NGON") package.ngons.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0),
         .sides = detail::disa_xml_number(*document, node, "Sides").value_or(0.0),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0),
         .inscribed = detail::disa_xml_bool(*document, node, "IsCircumscribed").value_or(true)});
    else if (object.type == "SymbolShape") package.symbol_shapes.push_back(
        {.id = id, .shape = detail::disa_xml_text(*document, node, "Shape").value_or(""),
         .line_width = detail::disa_xml_number(*document, node, "LineWidth"),
         .line_style = detail::disa_xml_text(*document, node, "LineStyle"),
         .fill_style = detail::disa_xml_text(*document, node, "FillStyle"),
         .line_visible = detail::disa_xml_bool(*document, node, "LineVisible"),
         .fill_visible = detail::disa_xml_bool(*document, node, "FillVisible"),
         .line_color = detail::disa_color(*document, node, "LineColor"),
         .fill_color = detail::disa_color(*document, node, "FillColor"),
         .fill_line_width = detail::disa_xml_number(*document, node, "FillLineWidth")});
    else if (object.type == "SymbolAttachment") package.attachments.push_back({
        .id = id, .board = detail::disa_xml_text(*document, node, "Board").value_or(""),
        .source = detail::disa_xml_text(*document, node, "Source").value_or(""),
        .mirror = detail::disa_xml_bool(*document, node, "Mirror").value_or(false),
        .keep_ratio = detail::disa_xml_bool(*document, node, "KeepRatio").value_or(false)});
    else if (object.type == "Pin") {
      const auto location = point(*document, node, "Location");
      package.pins.push_back({.id = id,
        .electrical_type = detail::disa_xml_text(*document, node, "ElectricalType").value_or("Power"),
        .at = {.x = location.x, .y = location.y,
               .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0) * 180.0 / detail::kDisaPi},
        .length = detail::disa_xml_number(*document, node, "PinLength").value_or(0.0),
        .visible = detail::disa_xml_bool(*document, node, "PinVisible").value_or(true),
        .pin_shape = detail::disa_xml_text(*document, node, "PinShape").value_or("Line"),
        .name_attribute_id = detail::disa_xml_text(*document, node, "PinName").value_or(""),
        .number_attribute_id = detail::disa_xml_text(*document, node, "PinNumber").value_or(""),
        .attributes = child_texts(*document, node, "Attribute")});
    } else if (object.type == "Symbol") {
      DisaSymbolRecord symbol{.id = id, .name = detail::disa_xml_text(*document, node, "Name").value_or(id),
                              .purpose = detail::disa_xml_text(*document, node, "Purpose").value_or(""),
                              .homogeneous = detail::disa_xml_bool(*document, node, "IsHomogeneous")};
      for (const auto subpart : detail::disa_xml_children(*document, node, "SubPart"))
        symbol.subparts.push_back({.name = detail::disa_xml_text(*document, subpart, "Name").value_or("1"),
                                   .shapes = child_texts(*document, subpart, "Shapes"),
                                   .mode = detail::disa_xml_text(*document, subpart, "Mode")});
      package.symbols.push_back(std::move(symbol));
    }
  }

  std::unordered_map<std::string, DisaSymbolAttributeRecord> attributes;
  for (const auto& item : package.attributes) attributes.emplace(item.id, item);
  for (std::size_t index = 0; index < package.pins.size(); ++index) {
    auto& pin = package.pins[index];
    pin.name = detail::disa_attribute_value(attributes, pin.name_attribute_id, package,
                                            "$.Pin[" + std::to_string(index) + "].PinName");
    pin.number = detail::disa_attribute_value(attributes, pin.number_attribute_id, package,
                                              "$.Pin[" + std::to_string(index) + "].PinNumber");
  }
  if (!has_blocking_disa_diagnostic(package)) {
    package.semantic_properties = detail::collect_semantic_properties(*document, false);
    if (projected_library) *projected_library = detail::validate_and_project_disa_symbol_package(package, max_curve_segments);
    else validate_disa_symbol_package(package, max_curve_segments);
  }
  if (has_blocking_disa_diagnostic(package)) package.symbols.clear();
  return package;
}

}  // namespace disa_converter
