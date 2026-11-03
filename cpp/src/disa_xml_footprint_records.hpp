#pragma once

#include "disa_converter/footprint.hpp"
#include "disa_xml_document.hpp"
#include "disa_footprint_props.hpp"

namespace disa_converter::detail {

inline DisaFootprintRecord read_disa_footprint_record(const DisaXmlDocument& document, std::size_t node,
                                                     const std::string& id, std::vector<std::string> pads,
                                                     std::vector<std::string> shapes) {
  return {id, disa_xml_text(document, node, "Name").value_or(id), std::move(pads), std::move(shapes),
          read_footprint_props(document, node).package_height_max};
}

inline std::optional<std::string> footprint_xml_uuid(const DisaXmlDocument& document, std::size_t node) {
  for (const auto field : {"uuid", "UUID", "Uuid"}) {
    const auto value = disa_xml_text(document, node, field);
    if (value && !value->empty()) return value;
  }
  return std::nullopt;
}

inline DisaPadStackRecord read_disa_pad_stack(const DisaXmlDocument& document, std::size_t node,
                                             const std::string& id) {
  DisaPadStackRecord stack{};
  stack.id = id;
  stack.name = disa_xml_text(document, node, "Name").value_or("");
  stack.pad_stack_type = disa_xml_text(document, node, "PadStackType").value_or("");
  for (const auto layer : disa_xml_children(document, node, "LayerPadShape"))
    stack.layer_pad_shapes.push_back({disa_xml_text(document, layer, "Layer").value_or(""),
      disa_xml_text(document, layer, "RegularPad").value_or(""),
      disa_xml_text(document, layer, "ThermalPad").value_or(""),
      disa_xml_text(document, layer, "AntiPad").value_or("")});
  const auto drills = disa_xml_children(document, node, "Drill");
  if (!drills.empty()) {
    stack.drill = DisaDrillRecord{
      disa_xml_text(document, drills.front(), "HoleShape").value_or(""),
      disa_xml_bool(document, drills.front(), "Plated").value_or(true), {}, {}, {}};
    for (const auto pos : disa_xml_children(document, drills.front(), "DrillArray"))
      stack.drill->positions.push_back({disa_xml_number(document, pos, "X").value_or(0),
                                       disa_xml_number(document, pos, "Y").value_or(0)});
    const auto tolerance = disa_xml_children(document, drills.front(), "HoleTolerance");
    if (!tolerance.empty())
      stack.drill->hole_tolerance = Point2D{disa_xml_number(document, tolerance.front(), "X").value_or(0),
                                          disa_xml_number(document, tolerance.front(), "Y").value_or(0)};
    const auto figures = disa_xml_children(document, drills.front(), "DrillFigure");
    if (!figures.empty()) stack.drill->figure = DisaDrillFigureRecord{
      disa_xml_text(document, figures.front(), "DrillFigureType").value_or(""),
      disa_xml_text(document, figures.front(), "Characters").value_or(""),
      disa_xml_number(document, figures.front(), "Width").value_or(0),
      disa_xml_number(document, figures.front(), "Height").value_or(0)};
  }
  return stack;
}

}  // namespace disa_converter::detail
