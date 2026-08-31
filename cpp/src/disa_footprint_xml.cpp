#include "disa_converter/footprint.hpp"

#include "disa_xml_document.hpp"

#include <algorithm>
#include <deque>
#include <initializer_list>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>

namespace disa_converter {
namespace {

constexpr std::size_t kMaxDisaBytes = 5U * 1024U * 1024U;
constexpr double kPi = 3.14159265358979323846;
constexpr std::string_view kDisaFootprintXmlNamespace =
    "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
using detail::DisaXmlDocument;
using detail::DisaXmlObject;

struct XmlReference {
  std::size_t field_node;
  std::vector<std::string_view> allowed_types;
};

FootprintDiagnostic blocking(std::string code, std::string message, std::string path = {}) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

bool one_of(std::string_view value, std::initializer_list<std::string_view> values) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool supported_type(std::string_view type) {
  return one_of(type, {"Footprint", "Pad", "PadStack", "PadShape", "Rectangle", "Circle2D", "Arc2D",
                       "LineSegment2D", "Polycurve2D", "Polygon2D", "Text2D", "FootprintAttribute",
                       "FootprintLine", "FootprintRegion"});
}

std::vector<std::string> child_texts(const DisaXmlDocument& document, std::size_t parent, std::string_view name) {
  std::vector<std::string> result;
  for (const auto child : detail::disa_xml_children(document, parent, name)) result.push_back(document.nodes[child].text);
  return result;
}

Point2D point(const DisaXmlDocument& document, std::size_t parent, std::string_view name) {
  const auto value = detail::disa_xml_point(document, parent, name);
  return value ? Point2D{.x = value->x, .y = value->y} : Point2D{};
}

std::optional<std::string> uuid(const DisaXmlDocument& document, std::size_t node) {
  for (const auto field : {"uuid", "UUID", "Uuid"}) {
    const auto value = detail::disa_xml_text(document, node, field);
    if (value && !value->empty()) return value;
  }
  return std::nullopt;
}

void append_refs(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                 std::initializer_list<std::string_view> allowed, std::vector<XmlReference>& result) {
  for (const auto child : detail::disa_xml_children(document, node, field)) {
    result.push_back({.field_node = child, .allowed_types = {allowed.begin(), allowed.end()}});
  }
}

void append_nested_refs(const DisaXmlDocument& document, std::size_t node, std::string_view group,
                        std::string_view field, std::initializer_list<std::string_view> allowed,
                        std::vector<XmlReference>& result) {
  for (const auto nested : detail::disa_xml_children(document, node, group)) {
    append_refs(document, nested, field, allowed, result);
  }
}

std::vector<XmlReference> references_for(const DisaXmlDocument& document, const DisaXmlObject& object) {
  std::vector<XmlReference> result;
  const auto node = object.node_index;
  if (object.type == "Footprint") {
    append_refs(document, node, "Pad", {"Pad"}, result);
    append_refs(document, node, "Shapes", {"FootprintLine", "FootprintRegion", "FootprintAttribute"}, result);
  } else if (object.type == "Pad") {
    append_refs(document, node, "PadStack", {"PadStack"}, result);
  } else if (object.type == "PadStack") {
    append_nested_refs(document, node, "LayerPadShape", "RegularPad", {"PadShape"}, result);
    append_nested_refs(document, node, "Drill", "HoleShape", {"Circle2D"}, result);
  } else if (object.type == "PadShape") {
    append_refs(document, node, "Shape", {"Rectangle", "Circle2D"}, result);
  } else if (object.type == "FootprintLine") {
    append_refs(document, node, "Shape", {"Polycurve2D", "Circle2D", "Arc2D"}, result);
  } else if (object.type == "FootprintRegion") {
    append_refs(document, node, "Shape", {"Polygon2D"}, result);
  } else if (object.type == "FootprintAttribute") {
    append_refs(document, node, "Text", {"Text2D"}, result);
  } else if (object.type == "Polygon2D") {
    append_refs(document, node, "Outline", {"Polycurve2D"}, result);
    append_refs(document, node, "Hole", {"Polycurve2D"}, result);
  } else if (object.type == "Polycurve2D") {
    append_refs(document, node, "Curve", {"LineSegment2D", "Arc2D"}, result);
  }
  return result;
}

const DisaXmlObject* object_at(const DisaXmlDocument& document, std::size_t node_index) {
  for (const auto& object : document.objects) {
    if (object.node_index == node_index) return &object;
  }
  return nullptr;
}

void push_unique(std::vector<FootprintDiagnostic>& diagnostics, FootprintDiagnostic diagnostic) {
  const auto duplicate = std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& existing) {
    return existing.code == diagnostic.code && existing.path == diagnostic.path;
  });
  if (!duplicate) diagnostics.push_back(std::move(diagnostic));
}

std::string normalized_path(std::string_view path) {
  std::string result;
  for (std::size_t index = 0; index < path.size(); ++index) {
    if (path[index] != '[') {
      result.push_back(path[index]);
      continue;
    }
    result += "[]";
    while (index < path.size() && path[index] != ']') ++index;
  }
  return result;
}

bool consumed_field(std::string_view type, std::string_view path) {
  if (path == "ID[]" || path == "uuid[]" || path == "UUID[]" || path == "Uuid[]") return true;
  if (type == "Footprint") return one_of(path, {"Name[]", "Pad[]", "Shapes[]"});
  if (type == "Pad")
    return one_of(path, {"Location[].X[]", "Location[].Y[]", "PadNumber[]", "PadStack[]", "Rotation[]"});
  if (type == "PadStack")
    return one_of(path, {"Name[]", "PadStackType[]", "LayerPadShape[].Layer[]",
                         "LayerPadShape[].RegularPad[]", "Drill[].HoleShape[]", "Drill[].Plated[]"});
  if (type == "PadShape") return path == "Shape[]";
  if (type == "Rectangle")
    return one_of(path, {"Position[].X[]", "Position[].Y[]", "Width[]", "Height[]", "Rotation[]"});
  if (type == "Circle2D") return one_of(path, {"CenterPoint[].X[]", "CenterPoint[].Y[]", "Radius[]"});
  if (type == "Arc2D")
    return one_of(path, {"CenterPoint[].X[]", "CenterPoint[].Y[]", "Radius[]", "StartAngle[]", "EndAngle[]"});
  if (type == "LineSegment2D")
    return one_of(path, {"StartPoint[].X[]", "StartPoint[].Y[]", "EndPoint[].X[]", "EndPoint[].Y[]"});
  if (type == "Polycurve2D") return path == "Curve[]";
  if (type == "Polygon2D") return one_of(path, {"Outline[]", "Hole[]"});
  if (type == "Text2D")
    return one_of(path, {"Text[]", "OriginPoint[].X[]", "OriginPoint[].Y[]", "Rotation[]", "FontSize[]"});
  if (type == "FootprintAttribute")
    return one_of(path, {"Key[]", "Value[]", "Layer[]", "Text[]", "ValueVisible[]"});
  if (type == "FootprintLine") return one_of(path, {"Layer[]", "Shape[]", "LineWidth[]"});
  if (type == "FootprintRegion") return one_of(path, {"Layer[]", "RegionType[]", "Shape[]"});
  return false;
}

void validate_object_graph(const DisaXmlDocument& document, DisaFootprintPackage& package) {
  for (const auto& diagnostic : document.diagnostics) {
    package.diagnostics.push_back({diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.path});
  }
  std::unordered_set<std::size_t> reachable;
  std::deque<const DisaXmlObject*> queue;
  for (const auto& object : document.objects) {
    if (supported_type(object.type) && (!object.id || object.id->empty())) {
      push_unique(package.diagnostics,
                  blocking("XML_MALFORMED", "Supported DISA object requires a non-empty ID.",
                           document.nodes[object.node_index].path + ".ID[0]"));
    }
    if (object.type == "Footprint") {
      reachable.insert(object.node_index);
      queue.push_back(&object);
    }
  }

  std::unordered_set<std::size_t> checked;
  auto validate = [&](const DisaXmlObject& source, bool follow) {
    for (const auto& reference : references_for(document, source)) {
      const auto& field = document.nodes[reference.field_node];
      const auto found = document.id_index.find(field.text);
      if (found == document.id_index.end()) {
        push_unique(package.diagnostics,
                    blocking("MISSING_OBJECT_REFERENCE", "DFOO reference target is missing: " + field.text, field.path));
        continue;
      }
      const auto* target = object_at(document, found->second);
      if (target == nullptr) continue;
      if (follow) reachable.insert(target->node_index);
      const bool allowed = std::find(reference.allowed_types.begin(), reference.allowed_types.end(), target->type) !=
                           reference.allowed_types.end();
      if (!allowed) {
        push_unique(package.diagnostics,
                    blocking("UNSUPPORTED_DISA_OBJECT_TYPE",
                             "DFOO reference targets unsupported object type " + target->type + ".", field.path));
      } else if (follow && checked.insert(target->node_index).second) {
        queue.push_back(target);
      }
    }
  };

  while (!queue.empty()) {
    const auto* source = queue.front();
    queue.pop_front();
    checked.insert(source->node_index);
    validate(*source, true);
  }
  for (const auto& object : document.objects) {
    if (supported_type(object.type) && !checked.contains(object.node_index)) validate(object, false);
  }

  std::unordered_set<std::string> warned_types;
  std::set<std::pair<std::string, std::string>> warned_fields;
  for (const auto& object : document.objects) {
    if (!supported_type(object.type)) {
      if (!reachable.contains(object.node_index) && warned_types.insert(object.type).second) {
        package.diagnostics.push_back({"warning", "UNSUPPORTED_DISA_OBJECT_TYPE",
                                       "Unreferenced DFOO object type is not mapped: " + object.type,
                                       document.nodes[object.node_index].path});
      }
      continue;
    }
    for (const auto& path : detail::disa_xml_unmapped_leaf_paths(document, object.node_index, {})) {
      const auto normalized = normalized_path(path);
      if (!consumed_field(object.type, normalized) && warned_fields.emplace(object.type, normalized).second) {
        package.diagnostics.push_back({"warning", "UNMAPPED_DISA_FIELD",
                                       "DFOO field is preserved but not mapped: " + object.type + "." + normalized,
                                       document.nodes[object.node_index].path + "." + path});
      }
    }
  }
}

}  // namespace

DisaFootprintPackage parse_disa_footprint_package_xml(std::string_view source) {
  DisaFootprintPackage package{.format_id = "disa-xml-dfoo"};
  const auto document = detail::parse_disa_xml_document(source, kMaxDisaBytes, kDisaFootprintXmlNamespace);
  validate_object_graph(document, package);
  if (has_blocking_footprint_diagnostic(package)) return package;

  DisaFootprintRecordSet records;
  for (const auto& object : document.objects) {
    const auto node = object.node_index;
    const auto id = object.id.value_or("");
    if (object.type == "Footprint") {
      records.footprints.push_back({.id = id,
                                    .name = detail::disa_xml_text(document, node, "Name").value_or(id),
                                    .pads = child_texts(document, node, "Pad"),
                                    .shapes = child_texts(document, node, "Shapes")});
    } else if (object.type == "Rectangle") {
      records.rectangles.push_back({.id = id, .position = point(document, node, "Position"),
                                    .width = detail::disa_xml_number(document, node, "Width").value_or(0.0),
                                    .height = detail::disa_xml_number(document, node, "Height").value_or(0.0),
                                    .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0)});
    } else if (object.type == "Circle2D") {
      records.circles.push_back({.id = id, .center = point(document, node, "CenterPoint"),
                                 .radius = detail::disa_xml_number(document, node, "Radius").value_or(0.0)});
    } else if (object.type == "Arc2D") {
      records.arcs.push_back({.id = id, .center = point(document, node, "CenterPoint"),
                              .radius = detail::disa_xml_number(document, node, "Radius").value_or(0.0),
                              .start_angle = detail::disa_xml_number(document, node, "StartAngle").value_or(0.0),
                              .end_angle = detail::disa_xml_number(document, node, "EndAngle").value_or(0.0)});
    } else if (object.type == "LineSegment2D") {
      records.line_segments.push_back(
          {.id = id, .start = point(document, node, "StartPoint"), .end = point(document, node, "EndPoint")});
    } else if (object.type == "Polycurve2D") {
      records.polycurves.push_back({.id = id, .curves = child_texts(document, node, "Curve")});
    } else if (object.type == "Polygon2D") {
      records.polygons.push_back({.id = id, .outline = detail::disa_xml_text(document, node, "Outline").value_or(""),
                                  .holes = child_texts(document, node, "Hole")});
    } else if (object.type == "Text2D") {
      const auto origin = point(document, node, "OriginPoint");
      records.texts.push_back({.id = id, .uuid = uuid(document, node),
                               .text = detail::disa_xml_text(document, node, "Text").value_or(""),
                               .at = {.x = origin.x, .y = origin.y,
                                      .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0) *
                                                  180.0 / kPi},
                               .font_size = detail::disa_xml_number(document, node, "FontSize").value_or(1.0)});
    } else if (object.type == "FootprintAttribute") {
      records.attributes.push_back({.id = id, .uuid = uuid(document, node),
                                     .key = detail::disa_xml_text(document, node, "Key").value_or(""),
                                     .value = detail::disa_xml_text(document, node, "Value").value_or(""),
                                     .layer = detail::disa_xml_text(document, node, "Layer").value_or(""),
                                     .text = detail::disa_xml_text(document, node, "Text").value_or(""),
                                     .value_visible = detail::disa_xml_bool(document, node, "ValueVisible").value_or(true)});
    } else if (object.type == "FootprintLine") {
      records.lines.push_back({.id = id, .uuid = uuid(document, node),
                               .layer = detail::disa_xml_text(document, node, "Layer").value_or(""),
                               .shape = detail::disa_xml_text(document, node, "Shape").value_or(""),
                               .width = detail::disa_xml_number(document, node, "LineWidth").value_or(0.0)});
    } else if (object.type == "FootprintRegion") {
      records.regions.push_back({.id = id, .uuid = uuid(document, node),
                                 .layer = detail::disa_xml_text(document, node, "Layer").value_or(""),
                                 .region_type = detail::disa_xml_text(document, node, "RegionType").value_or(""),
                                 .shape = detail::disa_xml_text(document, node, "Shape").value_or("")});
    } else if (object.type == "Pad") {
      records.pads.push_back({.id = id, .uuid = uuid(document, node), .location = point(document, node, "Location"),
                              .number = detail::disa_xml_text(document, node, "PadNumber").value_or(""),
                              .pad_stack = detail::disa_xml_text(document, node, "PadStack").value_or(""),
                              .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0)});
    } else if (object.type == "PadStack") {
      DisaPadStackRecord stack{.id = id,
                               .name = detail::disa_xml_text(document, node, "Name").value_or(""),
                               .pad_stack_type = detail::disa_xml_text(document, node, "PadStackType").value_or("")};
      for (const auto layer : detail::disa_xml_children(document, node, "LayerPadShape")) {
        stack.layer_pad_shapes.push_back({.layer = detail::disa_xml_text(document, layer, "Layer").value_or(""),
                                          .regular_pad = detail::disa_xml_text(document, layer, "RegularPad").value_or("")});
      }
      const auto drills = detail::disa_xml_children(document, node, "Drill");
      if (!drills.empty()) {
        stack.drill = DisaDrillRecord{.hole_shape = detail::disa_xml_text(document, drills.front(), "HoleShape").value_or(""),
                                      .plated = detail::disa_xml_bool(document, drills.front(), "Plated").value_or(true)};
      }
      records.pad_stacks.push_back(std::move(stack));
    } else if (object.type == "PadShape") {
      records.pad_shapes.push_back({.id = id, .shapes = child_texts(document, node, "Shape")});
    }
  }
  package.ir = footprint_package_from_disa_records(records, package.diagnostics);
  return package;
}

}  // namespace disa_converter
