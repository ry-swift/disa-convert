#include "disa_converter/disa.hpp"

#include "disa_symbol_common.hpp"
#include "disa_xml_document.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <initializer_list>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace disa_converter {
namespace {

using detail::DisaXmlDocument;
using detail::DisaXmlObject;

struct XmlReference {
  std::size_t field_node;
  std::vector<std::string_view> allowed_types;
};

bool one_of(std::string_view value, std::initializer_list<std::string_view> values) {
  return std::find(values.begin(), values.end(), value) != values.end();
}

bool supported_type(std::string_view type) {
  return one_of(type, {"Symbol", "Pin", "SymbolAttribute", "FontDefinition", "Text2D", "SymbolText",
                       "SymbolShape", "LineSegment2D", "Polycurve2D", "Circle2D", "Ellipse2D", "Arc2D",
                       "Rectangle"});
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

void append_direct_refs(const DisaXmlDocument& document, std::size_t node, std::string_view field,
                        std::initializer_list<std::string_view> allowed, std::vector<XmlReference>& result) {
  for (const auto child : detail::disa_xml_children(document, node, field)) {
    result.push_back({.field_node = child, .allowed_types = {allowed.begin(), allowed.end()}});
  }
}

void append_nested_refs(const DisaXmlDocument& document, std::size_t node, std::string_view group,
                        std::string_view field, std::initializer_list<std::string_view> allowed,
                        std::vector<XmlReference>& result) {
  for (const auto nested : detail::disa_xml_children(document, node, group)) {
    append_direct_refs(document, nested, field, allowed, result);
  }
}

std::vector<XmlReference> references_for(const DisaXmlDocument& document, const DisaXmlObject& object) {
  std::vector<XmlReference> result;
  const auto node = object.node_index;
  if (object.type == "Symbol") {
    append_nested_refs(document, node, "SubPart", "Shapes",
                       {"Pin", "SymbolShape", "SymbolText", "Text2D", "SymbolAttribute"}, result);
  } else if (object.type == "Pin") {
    append_direct_refs(document, node, "PinName", {"SymbolAttribute"}, result);
    append_direct_refs(document, node, "PinNumber", {"SymbolAttribute"}, result);
  } else if (object.type == "SymbolAttribute") {
    append_direct_refs(document, node, "Text", {"Text2D"}, result);
  } else if (object.type == "Text2D") {
    append_direct_refs(document, node, "FontDefinition", {"FontDefinition"}, result);
  } else if (object.type == "SymbolText") {
    append_direct_refs(document, node, "Text", {"Text2D"}, result);
  } else if (object.type == "SymbolShape") {
    append_direct_refs(document, node, "Shape",
                       {"Rectangle", "Circle2D", "Ellipse2D", "LineSegment2D", "Polycurve2D", "Arc2D"}, result);
  } else if (object.type == "Polycurve2D") {
    append_direct_refs(document, node, "Curve", {"LineSegment2D", "Arc2D"}, result);
  }
  return result;
}

const DisaXmlObject* object_at(const DisaXmlDocument& document, std::size_t node_index) {
  for (const auto& object : document.objects) {
    if (object.node_index == node_index) return &object;
  }
  return nullptr;
}

void push_unique(std::vector<DisaDiagnostic>& diagnostics, DisaDiagnostic diagnostic) {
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
  if (path == "ID[]") return true;
  if (type == "Symbol") return one_of(path, {"Name[]", "SubPart[].Name[]", "SubPart[].Shapes[]"});
  if (type == "Pin")
    return one_of(path, {"ElectricalType[]", "PinLength[]", "PinVisible[]", "PinShape[]", "Location[].X[]",
                         "Location[].Y[]", "Rotation[]", "PinName[]", "PinNumber[]"});
  if (type == "SymbolAttribute") return one_of(path, {"Key[]", "Value[]", "Text[]", "ValueVisible[]"});
  if (type == "FontDefinition") return one_of(path, {"Align[]", "FontFamily[]", "Italic[]", "Weight[]"});
  if (type == "Text2D")
    return one_of(path, {"FontDefinition[]", "FontSize[]", "OriginPoint[].X[]", "OriginPoint[].Y[]", "Rotation[]",
                         "Text[]"});
  if (type == "SymbolText") return path == "Text[]";
  if (type == "SymbolShape")
    return one_of(path, {"Shape[]", "LineWidth[]", "LineStyle[]", "FillStyle[]", "LineVisible[]"});
  if (type == "LineSegment2D")
    return one_of(path, {"StartPoint[].X[]", "StartPoint[].Y[]", "EndPoint[].X[]", "EndPoint[].Y[]"});
  if (type == "Polycurve2D") return path == "Curve[]";
  if (type == "Circle2D") return one_of(path, {"CenterPoint[].X[]", "CenterPoint[].Y[]", "Radius[]"});
  if (type == "Ellipse2D")
    return one_of(path, {"CenterPoint[].X[]", "CenterPoint[].Y[]", "RadiusX[]", "RadiusY[]"});
  if (type == "Arc2D")
    return one_of(path, {"CenterPoint[].X[]", "CenterPoint[].Y[]", "Radius[]", "StartAngle[]", "EndAngle[]"});
  if (type == "Rectangle")
    return one_of(path, {"Position[].X[]", "Position[].Y[]", "Width[]", "Height[]", "Rotation[]"});
  return false;
}

void validate_object_graph(const DisaXmlDocument& document, DisaSymbolPackage& package) {
  for (const auto& diagnostic : document.diagnostics) {
    package.diagnostics.push_back({diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.path});
  }
  std::unordered_set<std::size_t> reachable;
  std::deque<const DisaXmlObject*> queue;
  for (const auto& object : document.objects) {
    if (supported_type(object.type) && (!object.id || object.id->empty())) {
      push_unique(package.diagnostics,
                  detail::disa_blocking("XML_MALFORMED", "Supported DISA object requires a non-empty ID.",
                                        document.nodes[object.node_index].path + ".ID[0]"));
    }
    if (object.type == "Symbol") {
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
        push_unique(package.diagnostics, detail::disa_blocking(
                                             "MISSING_OBJECT_REFERENCE", "DISA reference target is missing: " + field.text,
                                             field.path));
        continue;
      }
      const auto* target = object_at(document, found->second);
      if (target == nullptr) continue;
      if (follow) reachable.insert(target->node_index);
      const bool allowed = std::find(reference.allowed_types.begin(), reference.allowed_types.end(), target->type) !=
                           reference.allowed_types.end();
      if (!allowed) {
        push_unique(package.diagnostics,
                    detail::disa_blocking("UNSUPPORTED_DISA_OBJECT_TYPE",
                                          "DISA reference targets unsupported object type " + target->type + ".",
                                          field.path));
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
                                       "Unreferenced DISA object type is not mapped: " + object.type,
                                       document.nodes[object.node_index].path});
      }
      continue;
    }
    for (const auto& path : detail::disa_xml_unmapped_leaf_paths(document, object.node_index, {})) {
      const auto normalized = normalized_path(path);
      if (!consumed_field(object.type, normalized) && warned_fields.emplace(object.type, normalized).second) {
        package.diagnostics.push_back({"warning", "UNMAPPED_DISA_FIELD",
                                       "DISA field is preserved but not mapped: " + object.type + "." + normalized,
                                       document.nodes[object.node_index].path + "." + path});
      }
    }
  }
}

}  // namespace

DisaSymbolPackage parse_disa_symbol_package_xml(std::string_view source) {
  DisaSymbolPackage package{.format_id = "disa-xml-dsym"};
  const auto document = detail::parse_disa_xml_document(source, detail::kMaxDisaSymbolPackageBytes,
                                                        kDisaSymbolPackageXmlNamespace);
  validate_object_graph(document, package);
  if (has_blocking_disa_diagnostic(package)) return package;

  for (const auto& object : document.objects) {
    const auto node = object.node_index;
    const auto id = object.id.value_or("");
    if (object.type == "SymbolAttribute") {
      package.attributes.push_back({.id = id,
                                    .key = detail::disa_xml_text(document, node, "Key").value_or(""),
                                    .value = detail::disa_xml_text(document, node, "Value").value_or(""),
                                    .text = detail::disa_xml_text(document, node, "Text").value_or(""),
                                    .value_visible = detail::disa_xml_bool(document, node, "ValueVisible").value_or(true)});
    } else if (object.type == "FontDefinition") {
      package.font_definitions.push_back({.id = id,
                                          .align = detail::disa_xml_text(document, node, "Align").value_or(""),
                                          .font_family = detail::disa_xml_text(document, node, "FontFamily").value_or(""),
                                          .italic = detail::disa_xml_bool(document, node, "Italic"),
                                          .weight = detail::disa_xml_number(document, node, "Weight")});
    } else if (object.type == "Text2D") {
      package.texts.push_back({.id = id,
                               .font_definition = detail::disa_xml_text(document, node, "FontDefinition").value_or(""),
                               .font_size = detail::disa_xml_number(document, node, "FontSize"),
                               .origin = point(document, node, "OriginPoint"),
                               .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0),
                               .text = detail::disa_xml_text(document, node, "Text").value_or("")});
    } else if (object.type == "SymbolText") {
      package.symbol_texts.push_back(
          {.id = id, .text = detail::disa_xml_text(document, node, "Text").value_or("")});
    } else if (object.type == "Rectangle") {
      package.rectangles.push_back({.id = id, .position = point(document, node, "Position"),
                                    .width = detail::disa_xml_number(document, node, "Width").value_or(0.0),
                                    .height = detail::disa_xml_number(document, node, "Height").value_or(0.0),
                                    .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0)});
    } else if (object.type == "LineSegment2D") {
      package.line_segments.push_back(
          {.id = id, .start = point(document, node, "StartPoint"), .end = point(document, node, "EndPoint")});
    } else if (object.type == "Polycurve2D") {
      package.polycurves.push_back({.id = id, .curves = child_texts(document, node, "Curve")});
    } else if (object.type == "Circle2D") {
      package.circles.push_back({.id = id, .center = point(document, node, "CenterPoint"),
                                 .radius = detail::disa_xml_number(document, node, "Radius").value_or(0.0)});
    } else if (object.type == "Ellipse2D") {
      DisaSymbolEllipseRecord ellipse{.id = id, .center = point(document, node, "CenterPoint"),
                                      .radius_x = detail::disa_xml_number(document, node, "RadiusX").value_or(0.0),
                                      .radius_y = detail::disa_xml_number(document, node, "RadiusY").value_or(0.0)};
      if (std::abs(ellipse.radius_x - ellipse.radius_y) > 1e-9) {
        package.diagnostics.push_back(detail::disa_blocking(
            "UNSUPPORTED_SYMBOL_ELLIPSE", "GSYM cannot represent a non-circular DISA Ellipse2D without loss.",
            document.nodes[node].path));
      }
      package.ellipses.push_back(std::move(ellipse));
    } else if (object.type == "Arc2D") {
      package.arcs.push_back({.id = id, .center = point(document, node, "CenterPoint"),
                              .radius = detail::disa_xml_number(document, node, "Radius").value_or(0.0),
                              .start_angle = detail::disa_xml_number(document, node, "StartAngle").value_or(0.0),
                              .end_angle = detail::disa_xml_number(document, node, "EndAngle").value_or(0.0)});
    } else if (object.type == "SymbolShape") {
      package.symbol_shapes.push_back({.id = id,
                                       .shape = detail::disa_xml_text(document, node, "Shape").value_or(""),
                                       .line_width = detail::disa_xml_number(document, node, "LineWidth"),
                                       .line_style = detail::disa_xml_text(document, node, "LineStyle"),
                                       .fill_style = detail::disa_xml_text(document, node, "FillStyle"),
                                       .line_visible = detail::disa_xml_bool(document, node, "LineVisible")});
    } else if (object.type == "Pin") {
      DisaPinRecord pin{.id = id,
                        .electrical_type = detail::disa_xml_text(document, node, "ElectricalType").value_or("Power"),
                        .length = detail::disa_xml_number(document, node, "PinLength").value_or(0.0),
                        .visible = detail::disa_xml_bool(document, node, "PinVisible").value_or(true),
                        .pin_shape = detail::disa_xml_text(document, node, "PinShape").value_or("Line"),
                        .name_attribute_id = detail::disa_xml_text(document, node, "PinName").value_or(""),
                        .number_attribute_id = detail::disa_xml_text(document, node, "PinNumber").value_or("")};
      const auto location = point(document, node, "Location");
      pin.at = {.x = location.x, .y = location.y,
                .rotation = detail::disa_xml_number(document, node, "Rotation").value_or(0.0) * 180.0 /
                            detail::kDisaPi};
      package.pins.push_back(std::move(pin));
    } else if (object.type == "Symbol") {
      DisaSymbolRecord symbol{.id = id, .name = detail::disa_xml_text(document, node, "Name").value_or(id)};
      for (const auto subpart : detail::disa_xml_children(document, node, "SubPart")) {
        symbol.subparts.push_back({.name = detail::disa_xml_text(document, subpart, "Name").value_or("1"),
                                   .shapes = child_texts(document, subpart, "Shapes")});
      }
      package.symbols.push_back(std::move(symbol));
    }
  }

  std::unordered_map<std::string, DisaSymbolAttributeRecord> attributes;
  for (const auto& attribute : package.attributes) attributes.emplace(attribute.id, attribute);
  for (std::size_t index = 0; index < package.pins.size(); ++index) {
    auto& pin = package.pins[index];
    pin.name = detail::disa_attribute_value(attributes, pin.name_attribute_id, package,
                                            "$.Pin[" + std::to_string(index) + "].PinName");
    pin.number = detail::disa_attribute_value(attributes, pin.number_attribute_id, package,
                                              "$.Pin[" + std::to_string(index) + "].PinNumber");
  }
  if (!has_blocking_disa_diagnostic(package)) validate_disa_symbol_package(package);
  return package;
}

}  // namespace disa_converter
