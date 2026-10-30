#include "disa_converter/footprint.hpp"
#include "disa_parse_internal.hpp"

#include "disa_xml_document.hpp"
#include "disa_standard.hpp"
#include "disa_compatibility.hpp"
#include "disa_semantic_properties.hpp"
#include "disa_geometry.hpp"
#include "disa_rectangle_geometry.hpp"
#include "footprint_image_geometry.hpp"
#include "disa_font_geometry.hpp"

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

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;
constexpr std::string_view kDisaFootprintXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
using detail::DisaXmlDocument;

struct Object { std::string type; std::size_t node = 0U; std::string id; };
struct Reference { std::size_t field = 0U; std::vector<std::string_view> allowed; };

bool supported(std::string_view type) {
  return detail::standard_object_supported(type, true);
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

std::optional<std::string> uuid(const DisaXmlDocument& document, std::size_t node) {
  for (const auto field : {"uuid", "UUID", "Uuid"}) {
    const auto value = detail::disa_xml_text(document, node, field);
    if (value && !value->empty()) return value;
  }
  return std::nullopt;
}

std::optional<std::string> attribute(const detail::DisaXmlNode& node, std::string_view name) {
  const auto found = std::find_if(node.attributes.begin(), node.attributes.end(),
                                  [name](const auto& item) { return item.name == name; });
  return found == node.attributes.end() ? std::nullopt : std::optional<std::string>(found->value);
}

void block(DisaFootprintPackage& package, std::string code, std::string message, std::string path = {}) {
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
  if (object.type == "Footprint") {
    append_refs(document, object.node, "Pad", {"Pad"}, result);
    append_refs(document, object.node, "Shapes",
                {"FootprintLine", "FootprintRegion", "FootprintAttribute", "FootprintText", "FootprintImage"}, result);
  } else if (object.type == "Pad") append_refs(document, object.node, "PadStack", {"PadStack"}, result);
  else if (object.type == "PadStack") {
    append_nested_refs(document, object.node, "LayerPadShape", "RegularPad", {"PadShape"}, result);
    append_nested_refs(document, object.node, "LayerPadShape", "ThermalPad", {"PadShape"}, result);
    append_nested_refs(document, object.node, "LayerPadShape", "AntiPad", {"PadShape"}, result);
    append_nested_refs(document, object.node, "Drill", "HoleShape", {"Circle2D", "Rectangle"}, result);
  } else if (object.type == "PadShape") append_refs(document, object.node, "Shape", {"Rectangle", "Circle2D", "Polygon2D", "Donut", "Stroke"}, result);
  else if (object.type == "Stroke") append_refs(document, object.node, "Curve", {"LineSegment2D", "Arc2D", "EllipticArc2D", "BezierCurve2D", "Polycurve2D"}, result);
  else if (object.type == "FootprintLine")
    append_refs(document, object.node, "Shape", {"Polycurve2D", "Circle2D", "Ellipse2D", "Arc2D",
        "EllipticArc2D", "LineSegment2D", "Rectangle", "BezierCurve2D", "NGON"}, result);
  else if (object.type == "FootprintRegion") append_refs(document, object.node, "Shape", {"Polygon2D", "Donut", "Stroke"}, result);
  else if (object.type == "FootprintImage") {
    append_refs(document, object.node, "Board", {"Rectangle"}, result);
    append_refs(document, object.node, "Source", {"Polygon2D", "Donut", "Stroke"}, result);
  }
  else if (object.type == "FootprintAttribute" || object.type == "FootprintText")
    append_refs(document, object.node, "Text", {"Text2D"}, result);
  else if (object.type == "Text2D") append_refs(document, object.node, "FontDefinition", {"FontDefinition"}, result);
  else if (object.type == "Polygon2D") {
    append_refs(document, object.node, "Outline", {"Polycurve2D", "Circle2D", "Ellipse2D", "Rectangle", "NGON"}, result);
    append_refs(document, object.node, "Hole", {"Polycurve2D", "Circle2D", "Ellipse2D", "Rectangle", "NGON"}, result);
  } else if (object.type == "Polycurve2D")
    append_refs(document, object.node, "Curve", {"LineSegment2D", "Arc2D", "Rectangle", "BezierCurve2D",
        "EllipticArc2D", "Polycurve2D"}, result);
  return result;
}

// 只有全部活动引用都来自锡膏层 RegularPad 的矩形才允许零尺寸占位。
// 共用几何若同时用于铜层、孔或图形，仍必须严格验证正尺寸。
std::unordered_set<std::size_t> empty_paste_rectangles(const DisaXmlDocument& doc,
    const std::vector<Object>& objects, const std::unordered_map<std::string, std::size_t>& ids,
    const std::unordered_set<std::size_t>& active) {
  std::unordered_map<std::size_t, bool> usage;
  const auto mark = [&](const std::string& id, bool paste) {
    const auto found = ids.find(id);
    if (found == ids.end() || objects[found->second].type != "Rectangle") return;
    const auto node = objects[found->second].node;
    auto [it, inserted] = usage.emplace(node, paste);
    if (!inserted) it->second = it->second && paste;
  };
  for (const auto index : active) {
    const auto& object = objects[index];
    if (object.type != "PadShape")
      for (const auto& ref : references(doc, object)) mark(node_text(doc, ref.field), false);
    if (object.type != "PadStack") continue;
    for (const auto layer : detail::disa_xml_children(doc, object.node, "LayerPadShape")) {
      const auto name = detail::disa_xml_text(doc, layer, "Layer").value_or("");
      for (const auto field : {"RegularPad", "ThermalPad", "AntiPad"}) {
        const auto found = ids.find(detail::disa_xml_text(doc, layer, field).value_or(""));
        if (found == ids.end() || objects[found->second].type != "PadShape") continue;
        const bool paste = std::string_view(field) == "RegularPad" &&
                           (name == "TopPasteMaskLayer" || name == "BottomPasteMaskLayer");
        for (const auto& id : child_texts(doc, objects[found->second].node, "Shape")) mark(id, paste);
      }
    }
  }
  std::unordered_set<std::size_t> result;
  for (const auto& [node, paste] : usage) if (paste) result.insert(node);
  return result;
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source) {
  return detail::parse_disa_footprint_package_document(
      detail::parse_disa_xml_document(source, {.max_bytes = kMaxDisaBytes}));
}

DisaFootprintPackage detail::parse_disa_footprint_package_document(DisaXmlDocument owner,
                                                                 std::size_t max_curve_segments) {
  DisaFootprintPackage package{.format_id = "disa-xml-dfoo"};
  auto* document = &owner;
  if (document->diagnostics.empty()) detail::normalize_disa_namespace(*document);
  if (document->diagnostics.empty()) detail::normalize_disa_identifiers(*document);
  for (const auto& diagnostic : document->diagnostics)
    package.diagnostics.push_back({diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.path});
  if (!document->diagnostics.empty() || !document->root_index) return package;
  const auto root = *document->root_index;
  if (document->nodes[root].name != "root" || attribute(document->nodes[root], "xmlns") != kDisaFootprintXmlNamespace) {
    block(package, "XML_NAMESPACE_MISMATCH", "XML root or namespace is not a native DISA footprint package.",
         document->nodes[root].path);
    return package;
  }

  std::vector<Object> objects;
  for (const auto& d : detail::validate_standard_cycles(*document, "Footprint"))
    package.diagnostics.push_back({d.severity, d.code, d.message, d.path});
  std::unordered_map<std::string, std::size_t> ids;
  std::unordered_map<std::string, bool> hidden_texts;
  std::unordered_set<std::size_t> duplicate_objects;
  for (const auto node : document->nodes[root].children) {
    if (document->nodes[node].type != detail::DisaXmlNodeType::Element) continue;
    Object object{document->nodes[node].name, node, detail::disa_xml_text(*document, node, "ID").value_or("")};
    if (const auto text = detail::disa_xml_text(*document, node, "Text"); text && !text->empty()) {
      const auto entry = hidden_texts.try_emplace(*text, true).first;
      // 资格取原始文档的全部消费者，不能因未被某个Footprint激活而遗漏可见引用。
      entry->second = entry->second && object.type == "FootprintAttribute" &&
          detail::disa_xml_bool(*document, node, "KeyVisible") == false &&
          detail::disa_xml_bool(*document, node, "ValueVisible") == false;
    }
    const auto index = objects.size();
    if (supported(object.type) && object.id.empty())
      block(package, "XML_MALFORMED", "Supported DFOO object requires a non-empty ID.",
           document->nodes[node].path + ".ID[0]");
    if (!object.id.empty()) {
      const auto [found, inserted] = ids.emplace(object.id, index);
      if (!inserted) {
        duplicate_objects.insert(found->second);
        duplicate_objects.insert(index);
        block(package, "DUPLICATE_DISA_ID", "DFOO object ID is duplicated: " + object.id,
             document->nodes[node].path + ".ID[0]");
      }
    }
    objects.push_back(std::move(object));
  }

  std::unordered_set<std::size_t> active;
  std::deque<std::size_t> pending;
  for (std::size_t index = 0; index < objects.size(); ++index) {
    if (objects[index].type == "Footprint") {
      active.insert(index);
      pending.push_back(index);
    }
  }
  if (pending.empty()) block(package, "MISSING_ACTIVE_ROOT", "XML contains no native DISA Footprint object.",
                            document->nodes[root].path);
  while (!pending.empty()) {
    const auto source_index = pending.front();
    pending.pop_front();
    for (const auto& reference : references(*document, objects[source_index])) {
      const auto value = node_text(*document, reference.field);
      const auto found = ids.find(value);
      if (found == ids.end()) {
        block(package, "MISSING_OBJECT_REFERENCE", "DFOO reference target is missing: " + value,
             document->nodes[reference.field].path);
        continue;
      }
      const auto& target = objects[found->second];
      if (std::find(reference.allowed.begin(), reference.allowed.end(), target.type) == reference.allowed.end()) {
        block(package, "UNSUPPORTED_DISA_OBJECT_TYPE", "DFOO reference targets unsupported object type " + target.type + '.',
             document->nodes[reference.field].path);
        continue;
      }
      if (active.insert(found->second).second) pending.push_back(found->second);
    }
  }

  const auto paste_rectangles = empty_paste_rectangles(*document, objects, ids, active);
  detail::DisaEmbeddedFonts embedded_fonts(*document);
  std::size_t font_work = detail::kGeometryMaxWork;
  std::unordered_set<std::string> active_texts;
  for (const auto index : active) if (objects[index].type == "Text2D") active_texts.insert(objects[index].id);
  DisaFootprintRecordSet records;
  for (std::size_t index = 0; index < objects.size(); ++index) {
    const auto& object = objects[index];
    if (!supported(object.type) || object.id.empty() || duplicate_objects.contains(index)) continue;
    if (!active.contains(index)) continue;
    const bool embedded = object.type == "Text2D" ? embedded_fonts.matches(object.node) :
        object.type == "FontDefinition" && embedded_fonts.covers_font(object.node, active_texts);
    for (const auto& d : detail::validate_standard_object(*document, object.node, true,
                                                         paste_rectangles.contains(object.node), embedded))
      package.diagnostics.push_back({d.severity, d.code, d.message, d.path});
    const auto node = object.node;
    const auto& id = object.id;
    if (object.type == "Footprint") records.footprints.push_back(
        {.id = id, .name = detail::disa_xml_text(*document, node, "Name").value_or(id),
         .pads = child_texts(*document, node, "Pad"), .shapes = child_texts(*document, node, "Shapes")});
    else if (object.type == "FootprintImage") records.images.push_back(
        detail::read_footprint_image_record(*document, node, id, uuid(*document, node)));
    else if (object.type == "Rectangle") records.rectangles.push_back(
        {.id = id, .position = point(*document, node, "Position"),
         .width = detail::disa_xml_number(*document, node, "Width").value_or(0.0),
         .height = detail::disa_xml_number(*document, node, "Height").value_or(0.0),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0),
         .chamfer_x = detail::compatible_rectangle_chamfer(*document, node, "ChamferX"),
         .chamfer_y = detail::compatible_rectangle_chamfer(*document, node, "ChamferY"),
         .corners = detail::read_rectangle_corners(*document, node)});
    else if (object.type == "Circle2D") records.circles.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0)});
    else if (object.type == "Ellipse2D") records.ellipses.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius_x = detail::disa_xml_number(*document, node, "RadiusX").value_or(0),
         .radius_y = detail::disa_xml_number(*document, node, "RadiusY").value_or(0),
         .axis_x = detail::disa_xml_children(*document, node, "AxisX").empty()
                       ? Point2D{1, 0} : point(*document, node, "AxisX")});
    else if (object.type == "EllipticArc2D") records.elliptic_arcs.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius_x = detail::disa_xml_number(*document, node, "RadiusX").value_or(0),
         .radius_y = detail::disa_xml_number(*document, node, "RadiusY").value_or(0),
         .axis_x = detail::disa_xml_children(*document, node, "AxisX").empty()
                       ? Point2D{1, 0} : point(*document, node, "AxisX"),
         .start_angle = detail::disa_xml_number(*document, node, "StartAngle").value_or(0),
         .end_angle = detail::disa_xml_number(*document, node, "EndAngle").value_or(0)});
    else if (object.type == "NGON") records.ngons.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0),
         .sides = detail::disa_xml_number(*document, node, "Sides").value_or(0),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0),
         .inscribed = detail::disa_xml_bool(*document, node, "IsCircumscribed").value_or(true)});
    else if (object.type == "BezierCurve2D") {
      DisaSymbolBezierRecord curve{.id = id};
      for (const auto control : detail::disa_xml_children(*document, node, "ControlPoint"))
        curve.points.push_back({detail::disa_xml_number(*document, control, "X").value_or(0),
                                detail::disa_xml_number(*document, control, "Y").value_or(0)});
      records.beziers.push_back(std::move(curve));
    }
    else if (object.type == "Arc2D") records.arcs.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0),
         .start_angle = detail::disa_xml_number(*document, node, "StartAngle").value_or(0.0),
         .end_angle = detail::disa_xml_number(*document, node, "EndAngle").value_or(0.0)});
    else if (object.type == "LineSegment2D") records.line_segments.push_back(
        {.id = id, .start = point(*document, node, "StartPoint"), .end = point(*document, node, "EndPoint")});
    else if (object.type == "Polycurve2D") records.polycurves.push_back(
        {.id = id, .curves = child_texts(*document, node, "Curve")});
    else if (object.type == "Polygon2D") records.polygons.push_back(
        {.id = id, .outline = detail::disa_xml_text(*document, node, "Outline").value_or(""),
         .holes = child_texts(*document, node, "Hole")});
    else if (object.type == "Donut") records.donuts.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .inner_radius = detail::disa_xml_number(*document, node, "InnerRadius").value_or(0),
         .outer_radius = detail::disa_xml_number(*document, node, "OuterRadius").value_or(0)});
    else if (object.type == "Stroke") records.strokes.push_back(
        {.id = id, .curve = detail::disa_xml_text(*document, node, "Curve").value_or(""),
         .width = detail::disa_xml_number(*document, node, "Width").value_or(0)});
    else if (object.type == "Text2D") {
      const auto origin = point(*document, node, "OriginPoint");
      records.texts.push_back({.id = id, .uuid = uuid(*document, node),
        .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
        .at = {.x = origin.x, .y = origin.y,
               .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0) * 180.0 / kPi},
        .font_size = detail::disa_xml_number(*document, node, "FontSize"),
        .font_definition = detail::disa_xml_text(*document, node, "FontDefinition").value_or(""),
        .mirrored = detail::disa_xml_bool(*document, node, "Mirror").value_or(false),
        .hidden_attribute_only = hidden_texts.contains(id) && hidden_texts.at(id)});
      if (embedded) try {
        records.texts.back().glyphs = std::make_shared<const std::vector<std::vector<Point2D>>>(
            embedded_fonts.project(node, max_curve_segments, font_work).polygons);
        package.diagnostics.push_back({"warning", "EMBEDDED_FONT_OUTLINED",
            "匹配的内嵌字形按实际填充面输出；曲线轮廓误差不超过0.001mm，原文与字体参数保留", document->nodes[node].path});
      }
      catch (const detail::GeometryResourceLimit& error) { block(package, "RESOURCE_LIMIT_EXCEEDED", error.what(), document->nodes[node].path); }
      catch (const detail::GeometryPrecisionLimit& error) { block(package, "TARGET_PRECISION_LIMIT", error.what(), document->nodes[node].path); }
      catch (const detail::EmbeddedFontUnsupported& error) { block(package, "TARGET_SEMANTICS_UNCONFIRMED", error.what(), document->nodes[node].path); }
      catch (const std::exception& error) { block(package, "INVALID_DISA_GEOMETRY", error.what(), document->nodes[node].path); }
    } else if (object.type == "FontDefinition") {
      records.fonts.push_back({.id = id, .align = detail::disa_xml_text(*document, node, "Align").value_or(""),
        .font_family = detail::disa_xml_text(*document, node, "FontFamily").value_or(""),
        .italic = detail::disa_xml_bool(*document, node, "Italic"),
        .weight = detail::disa_xml_number(*document, node, "Weight"),
        .width = detail::disa_xml_number(*document, node, "Width")});
    } else if (object.type == "FootprintAttribute" || object.type == "FootprintText") records.attributes.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .key = object.type == "FootprintAttribute"
                    ? detail::disa_xml_text(*document, node, "Key").value_or("") : "",
         .value = object.type == "FootprintAttribute"
                      ? detail::disa_xml_text(*document, node, "Value").value_or("") : "",
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
         .value_visible = object.type == "FootprintText" ||
                          detail::disa_xml_bool(*document, node, "ValueVisible").value_or(true),
         .source_type = object.type});
    else if (object.type == "FootprintLine") records.lines.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .shape = detail::disa_xml_text(*document, node, "Shape").value_or(""),
         .width = detail::disa_xml_number(*document, node, "LineWidth").value_or(0.0)});
    else if (object.type == "FootprintRegion") records.regions.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .region_type = detail::disa_xml_text(*document, node, "RegionType").value_or(""),
         .shape = detail::disa_xml_text(*document, node, "Shape").value_or(""),
         .prohibited_options = child_texts(*document, node, "ProhibitedOption")});
    else if (object.type == "Pad") records.pads.push_back(
        {.id = id, .uuid = uuid(*document, node), .location = point(*document, node, "Location"),
         .number = detail::disa_xml_text(*document, node, "PadNumber").value_or(""),
         .pad_stack = detail::disa_xml_text(*document, node, "PadStack").value_or(""),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0)});
    else if (object.type == "PadStack") {
      DisaPadStackRecord stack{.id = id, .name = detail::disa_xml_text(*document, node, "Name").value_or(""),
                               .pad_stack_type = detail::disa_xml_text(*document, node, "PadStackType").value_or("")};
      for (const auto layer : detail::disa_xml_children(*document, node, "LayerPadShape"))
        stack.layer_pad_shapes.push_back({.layer = detail::disa_xml_text(*document, layer, "Layer").value_or(""),
          .regular_pad = detail::disa_xml_text(*document, layer, "RegularPad").value_or(""),
          .thermal_pad = detail::disa_xml_text(*document, layer, "ThermalPad").value_or(""),
          .anti_pad = detail::disa_xml_text(*document, layer, "AntiPad").value_or("")});
      const auto drills = detail::disa_xml_children(*document, node, "Drill");
      if (!drills.empty()) {
        stack.drill = DisaDrillRecord{
          .hole_shape = detail::disa_xml_text(*document, drills.front(), "HoleShape").value_or(""),
          .plated = detail::disa_xml_bool(*document, drills.front(), "Plated").value_or(true)};
        for (const auto pos : detail::disa_xml_children(*document, drills.front(), "DrillArray"))
          stack.drill->positions.push_back({detail::disa_xml_number(*document, pos, "X").value_or(0),
                                            detail::disa_xml_number(*document, pos, "Y").value_or(0)});
        if (!detail::disa_xml_children(*document, drills.front(), "HoleTolerance").empty())
          stack.drill->hole_tolerance = point(*document, drills.front(), "HoleTolerance");
        const auto figures = detail::disa_xml_children(*document, drills.front(), "DrillFigure");
        if (!figures.empty()) stack.drill->figure = DisaDrillFigureRecord{
          .type = detail::disa_xml_text(*document, figures.front(), "DrillFigureType").value_or(""),
          .characters = detail::disa_xml_text(*document, figures.front(), "Characters").value_or(""),
          .width = detail::disa_xml_number(*document, figures.front(), "Width").value_or(0),
          .height = detail::disa_xml_number(*document, figures.front(), "Height").value_or(0)};
      }
      records.pad_stacks.push_back(std::move(stack));
    } else if (object.type == "PadShape") records.pad_shapes.push_back(
        {.id = id, .shapes = child_texts(*document, node, "Shape")});
  }
  if (has_blocking_footprint_diagnostic(package)) return package;
  try {
    records.semantic_properties = detail::collect_semantic_properties(*document, true);
    package.ir = footprint_package_from_disa_records(records, package.diagnostics, max_curve_segments);
  }
  catch (const detail::GeometryResourceLimit& error) {
    block(package, "RESOURCE_LIMIT_EXCEEDED", error.what(), document->nodes[root].path);
  }
  catch (const std::exception& error) {
    block(package, "INVALID_FOOTPRINT_GEOMETRY", error.what(), document->nodes[root].path);
  }
  if (has_blocking_footprint_diagnostic(package)) package.ir.footprints.clear();
  return package;
}

}  // namespace disa_converter
