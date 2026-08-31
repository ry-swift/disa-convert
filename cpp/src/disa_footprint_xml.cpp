#include "disa_converter/footprint.hpp"

#include "disa_xml_document.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <initializer_list>
#include <memory>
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

bool one_of(std::string_view value, std::initializer_list<std::string_view> values) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool supported(std::string_view type) {
  return one_of(type, {"Footprint", "Pad", "PadStack", "PadShape", "Rectangle", "Circle2D", "Arc2D",
                       "LineSegment2D", "Polycurve2D", "Polygon2D", "Text2D", "FootprintAttribute",
                       "FootprintLine", "FootprintRegion"});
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

void warn(DisaFootprintPackage& package, std::string code, std::string message, std::string path = {}) {
  package.native_complete = false;
  const auto duplicate = std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& item) {
    return item.code == code && item.path == path;
  });
  if (!duplicate) package.diagnostics.push_back({"warning", std::move(code), std::move(message), std::move(path)});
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
    append_refs(document, object.node, "Shapes", {"FootprintLine", "FootprintRegion", "FootprintAttribute"}, result);
  } else if (object.type == "Pad") append_refs(document, object.node, "PadStack", {"PadStack"}, result);
  else if (object.type == "PadStack") {
    append_nested_refs(document, object.node, "LayerPadShape", "RegularPad", {"PadShape"}, result);
    append_nested_refs(document, object.node, "Drill", "HoleShape", {"Circle2D"}, result);
  } else if (object.type == "PadShape") append_refs(document, object.node, "Shape", {"Rectangle", "Circle2D"}, result);
  else if (object.type == "FootprintLine")
    append_refs(document, object.node, "Shape", {"Polycurve2D", "Circle2D", "Arc2D"}, result);
  else if (object.type == "FootprintRegion") append_refs(document, object.node, "Shape", {"Polygon2D"}, result);
  else if (object.type == "FootprintAttribute") append_refs(document, object.node, "Text", {"Text2D"}, result);
  else if (object.type == "Polygon2D") {
    append_refs(document, object.node, "Outline", {"Polycurve2D"}, result);
    append_refs(document, object.node, "Hole", {"Polycurve2D"}, result);
  } else if (object.type == "Polycurve2D")
    append_refs(document, object.node, "Curve", {"LineSegment2D", "Arc2D"}, result);
  return result;
}

bool valid_number(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                  DisaFootprintPackage& package) {
  const auto text = detail::disa_xml_text(document, node, field);
  if (!text) return true;
  const auto value = detail::disa_xml_number(document, node, field);
  if (value && std::isfinite(*value)) return true;
  warn(package, "INVALID_DISA_NUMBER", "DFOO numeric field is invalid.",
       document.nodes[detail::disa_xml_children(document, node, field).front()].path);
  return false;
}

bool valid_bool(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                DisaFootprintPackage& package) {
  const auto text = detail::disa_xml_text(document, node, field);
  if (!text || detail::disa_xml_bool(document, node, field)) return true;
  warn(package, "INVALID_DISA_BOOLEAN", "DFOO boolean field is invalid.",
       document.nodes[detail::disa_xml_children(document, node, field).front()].path);
  return false;
}

bool valid_point(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                 DisaFootprintPackage& package) {
  const auto groups = detail::disa_xml_children(document, node, field);
  return groups.empty() || (valid_number(document, groups.front(), "X", package) &&
                            valid_number(document, groups.front(), "Y", package));
}

bool valid_scalars(const DisaXmlDocument& document, const Object& object, DisaFootprintPackage& package) {
  const auto node = object.node;
  bool ok = true;
  if (object.type == "Pad")
    ok &= valid_number(document, node, "Rotation", package) && valid_point(document, node, "Location", package);
  else if (object.type == "PadStack") {
    for (const auto drill : detail::disa_xml_children(document, node, "Drill"))
      ok &= valid_bool(document, drill, "Plated", package);
  } else if (object.type == "Rectangle") {
    ok &= valid_number(document, node, "Width", package) && valid_number(document, node, "Height", package) &&
          valid_number(document, node, "Rotation", package) && valid_point(document, node, "Position", package);
  } else if (object.type == "Circle2D")
    ok &= valid_number(document, node, "Radius", package) && valid_point(document, node, "CenterPoint", package);
  else if (object.type == "Arc2D")
    ok &= valid_number(document, node, "Radius", package) && valid_number(document, node, "StartAngle", package) &&
          valid_number(document, node, "EndAngle", package) && valid_point(document, node, "CenterPoint", package);
  else if (object.type == "LineSegment2D")
    ok &= valid_point(document, node, "StartPoint", package) && valid_point(document, node, "EndPoint", package);
  else if (object.type == "Text2D")
    ok &= valid_number(document, node, "Rotation", package) && valid_number(document, node, "FontSize", package) &&
          valid_point(document, node, "OriginPoint", package);
  else if (object.type == "FootprintAttribute") ok &= valid_bool(document, node, "ValueVisible", package);
  else if (object.type == "FootprintLine") ok &= valid_number(document, node, "LineWidth", package);
  return ok;
}

void finish_partial(DisaFootprintPackage& package) {
  for (auto& diagnostic : package.diagnostics) {
    if (diagnostic.severity == "blocking") {
      diagnostic.severity = "warning";
      package.native_complete = false;
    }
  }
  if (!package.native_complete && std::none_of(package.diagnostics.begin(), package.diagnostics.end(),
                                               [](const auto& item) { return item.code == "PARTIAL_NATIVE_PROJECTION"; }))
    package.diagnostics.push_back({"warning", "PARTIAL_NATIVE_PROJECTION",
                                   "XML is preserved, but native footprint projection is incomplete.", "$"});
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source) {
  DisaFootprintPackage package{.format_id = "disa-xml-dfoo"};
  auto document = std::make_shared<DisaXmlDocument>(
      detail::parse_disa_xml_document(source, {.max_bytes = kMaxDisaBytes}));
  for (const auto& diagnostic : document->diagnostics)
    package.diagnostics.push_back({diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.path});
  if (!document->diagnostics.empty() || !document->root_index) return package;
  package.source_ast = document;

  const auto root = *document->root_index;
  if (document->nodes[root].name != "root" || attribute(document->nodes[root], "xmlns") != kDisaFootprintXmlNamespace) {
    warn(package, "XML_NAMESPACE_MISMATCH", "XML root or namespace is not a native DISA footprint package.",
         document->nodes[root].path);
    finish_partial(package);
    return package;
  }

  std::vector<Object> objects;
  std::unordered_map<std::string, std::size_t> ids;
  std::unordered_set<std::size_t> duplicate_objects;
  for (const auto node : document->nodes[root].children) {
    if (document->nodes[node].type != detail::DisaXmlNodeType::Element) continue;
    Object object{document->nodes[node].name, node, detail::disa_xml_text(*document, node, "ID").value_or("")};
    const auto index = objects.size();
    if (supported(object.type) && object.id.empty())
      warn(package, "XML_MALFORMED", "Supported DFOO object requires a non-empty ID.",
           document->nodes[node].path + ".ID[0]");
    if (!object.id.empty()) {
      const auto [found, inserted] = ids.emplace(object.id, index);
      if (!inserted) {
        duplicate_objects.insert(found->second);
        duplicate_objects.insert(index);
        warn(package, "DUPLICATE_DISA_ID", "DFOO object ID is duplicated: " + object.id,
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
  if (pending.empty()) warn(package, "MISSING_ACTIVE_ROOT", "XML contains no native DISA Footprint object.",
                            document->nodes[root].path);
  while (!pending.empty()) {
    const auto source_index = pending.front();
    pending.pop_front();
    for (const auto& reference : references(*document, objects[source_index])) {
      const auto value = node_text(*document, reference.field);
      const auto found = ids.find(value);
      if (found == ids.end()) {
        warn(package, "MISSING_OBJECT_REFERENCE", "DFOO reference target is missing: " + value,
             document->nodes[reference.field].path);
        continue;
      }
      const auto& target = objects[found->second];
      if (std::find(reference.allowed.begin(), reference.allowed.end(), target.type) == reference.allowed.end()) {
        warn(package, "UNSUPPORTED_DISA_OBJECT_TYPE", "DFOO reference targets unsupported object type " + target.type + '.',
             document->nodes[reference.field].path);
        continue;
      }
      if (active.insert(found->second).second) pending.push_back(found->second);
    }
  }

  DisaFootprintRecordSet records;
  for (std::size_t index = 0; index < objects.size(); ++index) {
    const auto& object = objects[index];
    if (!supported(object.type) || object.id.empty() || duplicate_objects.contains(index)) continue;
    if (active.contains(index) && !valid_scalars(*document, object, package)) continue;
    const auto node = object.node;
    const auto& id = object.id;
    if (object.type == "Footprint") records.footprints.push_back(
        {.id = id, .name = detail::disa_xml_text(*document, node, "Name").value_or(id),
         .pads = child_texts(*document, node, "Pad"), .shapes = child_texts(*document, node, "Shapes")});
    else if (object.type == "Rectangle") records.rectangles.push_back(
        {.id = id, .position = point(*document, node, "Position"),
         .width = detail::disa_xml_number(*document, node, "Width").value_or(0.0),
         .height = detail::disa_xml_number(*document, node, "Height").value_or(0.0),
         .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0)});
    else if (object.type == "Circle2D") records.circles.push_back(
        {.id = id, .center = point(*document, node, "CenterPoint"),
         .radius = detail::disa_xml_number(*document, node, "Radius").value_or(0.0)});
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
    else if (object.type == "Text2D") {
      const auto origin = point(*document, node, "OriginPoint");
      records.texts.push_back({.id = id, .uuid = uuid(*document, node),
        .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
        .at = {.x = origin.x, .y = origin.y,
               .rotation = detail::disa_xml_number(*document, node, "Rotation").value_or(0.0) * 180.0 / kPi},
        .font_size = detail::disa_xml_number(*document, node, "FontSize").value_or(1.0)});
    } else if (object.type == "FootprintAttribute") records.attributes.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .key = detail::disa_xml_text(*document, node, "Key").value_or(""),
         .value = detail::disa_xml_text(*document, node, "Value").value_or(""),
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .text = detail::disa_xml_text(*document, node, "Text").value_or(""),
         .value_visible = detail::disa_xml_bool(*document, node, "ValueVisible").value_or(true)});
    else if (object.type == "FootprintLine") records.lines.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .shape = detail::disa_xml_text(*document, node, "Shape").value_or(""),
         .width = detail::disa_xml_number(*document, node, "LineWidth").value_or(0.0)});
    else if (object.type == "FootprintRegion") records.regions.push_back(
        {.id = id, .uuid = uuid(*document, node),
         .layer = detail::disa_xml_text(*document, node, "Layer").value_or(""),
         .region_type = detail::disa_xml_text(*document, node, "RegionType").value_or(""),
         .shape = detail::disa_xml_text(*document, node, "Shape").value_or("")});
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
          .regular_pad = detail::disa_xml_text(*document, layer, "RegularPad").value_or("")});
      const auto drills = detail::disa_xml_children(*document, node, "Drill");
      if (!drills.empty()) stack.drill = DisaDrillRecord{
          .hole_shape = detail::disa_xml_text(*document, drills.front(), "HoleShape").value_or(""),
          .plated = detail::disa_xml_bool(*document, drills.front(), "Plated").value_or(true)};
      records.pad_stacks.push_back(std::move(stack));
    } else if (object.type == "PadShape") records.pad_shapes.push_back(
        {.id = id, .shapes = child_texts(*document, node, "Shape")});
  }
  package.ir = footprint_package_from_disa_records(records, package.diagnostics);
  if (has_blocking_footprint_diagnostic(package)) package.ir.footprints.clear();
  finish_partial(package);
  return package;
}

}  // namespace disa_converter
