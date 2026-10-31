#pragma once

#include "gftp_exporter_helpers.hpp"
#include "footprint_geometry.hpp"

#include <cmath>

namespace disa_converter::detail {
template <typename Shape>
SExprNode gftp_pad_shape_to_node(const Shape& layer, FootprintPadFrame frame, std::string custom_name = {}) {
  const auto raw = [](double millimetres) {
    return static_cast<double>(std::llround(millimetres * 1000000.0));
  };
  SExprNode node;
  if (layer.shape == "custom") {
    node = list({symbol_atom("custom"), list({symbol_atom("name"), string_atom(std::move(custom_name))}),
                 list({symbol_atom("offsetX"), number_atom(0)}), list({symbol_atom("offsetY"), number_atom(0)})});
    const auto append = [&](const std::vector<Point2D>& outline) {
      const auto points = native_pad_polygon(outline, frame);
      for (std::size_t i = 1; i < points.size(); ++i)
        node.items.push_back(list({symbol_atom("gr_line"),
            list({symbol_atom("start"), number_atom(raw(points[i - 1].x)), number_atom(raw(-points[i - 1].y))}),
            list({symbol_atom("end"), number_atom(raw(points[i].x)), number_atom(raw(-points[i].y))}),
            list({symbol_atom("width"), number_atom(0)})}));
    };
    if (layer.contours.empty()) append(layer.outline);
    else for (const auto& outline : layer.contours) append(outline);
    return node;
  }
  if (layer.shape == "circle") {
    node = list({symbol_atom("circle"), list({symbol_atom("diameter"), number_atom(raw(layer.size.x))})});
  } else {
    const bool swap = std::abs(std::sin(layer.rotation - frame.rotation)) > 0.5;
    const auto size = swap ? Point2D{layer.size.y, layer.size.x} : layer.size;
    if (layer.shape == "chamferedrect") {
      node = list({symbol_atom("chamferedrect"), list({symbol_atom("width"), number_atom(raw(size.x))}),
          list({symbol_atom("height"), number_atom(raw(size.y))}),
          list({symbol_atom("radius"), number_atom(raw(layer.chamfer_radius))}),
          list({symbol_atom("tl"), symbol_atom("true")}), list({symbol_atom("tr"), symbol_atom("true")}),
          list({symbol_atom("bl"), symbol_atom("true")}), list({symbol_atom("br"), symbol_atom("true")})});
    } else {
      const auto shape = layer.shape == "square" || layer.shape == "oval" ? layer.shape : "rectangle";
      node = list({symbol_atom(shape), list({symbol_atom("width"), number_atom(raw(size.x))}),
                    list({symbol_atom("height"), number_atom(raw(size.y))})});
    }
  }
  if (frame.shape_offsets) {
    const auto offset = native_pad_shape_offset(layer.offset, frame);
    node.items.push_back(list({symbol_atom("offsetX"), number_atom(raw(offset.x))}));
    node.items.push_back(list({symbol_atom("offsetY"), number_atom(raw(-offset.y))}));
  }
  return node;
}
}  // namespace disa_converter::detail
