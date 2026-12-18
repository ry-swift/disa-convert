#include "gftp_exporter_helpers.hpp"
#include "footprint_region_geometry.hpp"
#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
namespace {
SExprNode polygon_fill_to_list(const FootprintKeepoutIR& region) {
  if (!region.prohibited_options.empty()) throw std::runtime_error("Fill区域不能携带禁止选项");
  std::vector<Point2D> circle;
  if (region.shape == "Circle")
    circle = sample_arc(region.center, region.radius, 0, 2 * 3.14159265358979323846);
  else if (region.shape != "Polygon") throw std::runtime_error("填充面必须为圆或闭合多边形");
  const auto& outline = region.shape == "Circle" ? circle : region.outline;
  validate_simple_polygon(outline);
  std::vector<SExprNode> points{symbol_atom("pts")};
  points.reserve(outline.size());
  for (std::size_t i = 0; i + 1 < outline.size(); ++i)
    points.push_back(list({symbol_atom("xy"), number_atom(outline[i].x), number_atom(-outline[i].y)}));
  // 保留源层名的Fill不使用猜测的subclass编号改变其含义。
  std::vector<SExprNode> fields{symbol_atom("fp_poly"), list(std::move(points)),
      list({symbol_atom("stroke"), list({symbol_atom("width"), number_atom(0)}),
            list({symbol_atom("type"), symbol_atom("solid")})}),
      list({symbol_atom("fill"), symbol_atom("yes")}),
      list({symbol_atom("layer"), string_atom(region.layer)})};
  if (region.source_stamp && !region.source_stamp->empty())
    fields.push_back(list({symbol_atom("tstamp"), source_stamp_atom(*region.source_stamp)}));
  return list(std::move(fields));
}
}  // namespace

SExprNode gftp_keepout_to_list(const FootprintKeepoutIR& keepout) {
  const auto* fill_layer = keepout.region_type == "Fill" ? footprint_fill_layer(keepout.layer) : nullptr;
  if (fill_layer && fill_layer->polygon) return polygon_fill_to_list(keepout);
  const auto prohibited = [&](std::string_view source) {
    return std::find(keepout.prohibited_options.begin(), keepout.prohibited_options.end(), source) !=
        keepout.prohibited_options.end();
  };
  std::vector<SExprNode> boundary{symbol_atom("boundary"), list({symbol_atom("shape"),
      symbol_atom(keepout.shape == "Circle" ? "Circle" : "Polygon")})};
  if (keepout.shape == "Circle") {
    const auto x = quantize_s_expr_decimal(keepout.center.x), y = quantize_s_expr_decimal(-keepout.center.y);
    const auto radius = quantize_s_expr_decimal(keepout.radius);
    boundary.push_back(list({symbol_atom("parameters"),
        list({symbol_atom("at"), number_atom(x), number_atom(y)}),
        list({symbol_atom("size"), number_atom(2 * radius), number_atom(2 * radius)}),
        list({symbol_atom("angle"), number_atom(0)})}));
    boundary.push_back(list({symbol_atom("arc"),
        list({symbol_atom("start"), number_atom(x - radius), number_atom(y)}),
        list({symbol_atom("end"), number_atom(x - radius), number_atom(y)}),
        list({symbol_atom("center"), number_atom(x), number_atom(y)}),
        list({symbol_atom("radius"), number_atom(radius)}),
        list({symbol_atom("clockwise"), number_atom(1)})}));
  } else {
    for (std::size_t i = 1; i < keepout.outline.size(); ++i)
      boundary.push_back(list({symbol_atom("line"),
          list({symbol_atom("start"), number_atom(keepout.outline[i - 1].x), number_atom(-keepout.outline[i - 1].y)}),
          list({symbol_atom("end"), number_atom(keepout.outline[i].x), number_atom(-keepout.outline[i].y)})}));
  }
  const auto flag = [&](const char* key, bool denied) {
    return list({symbol_atom(key), symbol_atom(denied ? "not_allowed" : "allowed")});
  };
  if (keepout.region_type == "Fill") {
    if (!fill_layer)
      throw std::runtime_error("未校准的原生填充层");
    std::vector<SExprNode> items{symbol_atom("zone"),
        list({symbol_atom("net"), number_atom(0)}), list({symbol_atom("net_name"), string_atom("")}),
        list({symbol_atom("min_thickness"), number_atom(0)}),
        list({symbol_atom("type"), symbol_atom("static")}), list({symbol_atom("fill"), symbol_atom("yes")}),
        list(std::move(boundary)),
        list({symbol_atom("subclass"), number_atom(fill_layer->subclass_class), number_atom(fill_layer->subclass_layer)}),
        list({symbol_atom("subclass_des"), string_atom(std::string(fill_layer->class_description)),
              string_atom(std::string(fill_layer->layer_description))})};
    if (keepout.source_stamp && !keepout.source_stamp->empty())
      items.push_back(list({symbol_atom("tstamp"), source_stamp_atom(*keepout.source_stamp)}));
    return list(std::move(items));
  }
  if (keepout.region_type != "Keepout") throw std::runtime_error("规则边界不能序列化为实心或相反规则区域");
  std::vector<SExprNode> items{symbol_atom("keepout")};
  for (const auto& rule : kNativeKeepoutRules)
    items.push_back(flag(rule.flag, prohibited(rule.option)));
  items.push_back(flag("footprints", false));
  items.push_back(list(std::move(boundary)));
  const bool top = keepout.layer == "TopLayer", bottom = keepout.layer == "BottomLayer";
  items.push_back(list({symbol_atom("subclass"), number_atom(19), number_atom(top ? 0 : bottom ? 127 : -3)}));
  items.push_back(list({symbol_atom("subclass_des"), string_atom("Route Keepout"),
                       string_atom(top ? "TOP" : bottom ? "BOTTOM" : "All")}));
  if (keepout.source_stamp && !keepout.source_stamp->empty())
    items.push_back(list({symbol_atom("tstamp"), source_stamp_atom(*keepout.source_stamp)}));
  return list(std::move(items));
}

std::vector<SExprNode> gftp_region_to_nodes(const FootprintKeepoutIR& region) {
  if (region.region_type != "Keepin") return {gftp_keepout_to_list(region)};
  if (region.shape != "Polygon" || region.outline.size() < 4)
    throw std::runtime_error("Keepin中性边界必须是完整闭合折线");
  std::vector<SExprNode> nodes;
  for (std::size_t i = 1; i < region.outline.size(); ++i) {
    // Keepin的禁止语义由原生property承载；边界不得生成相反的keepout或实心填充。
    std::vector<SExprNode> fields{symbol_atom("fp_line"),
        list({symbol_atom("start"), number_atom(region.outline[i - 1].x), number_atom(-region.outline[i - 1].y)}),
        list({symbol_atom("end"), number_atom(region.outline[i].x), number_atom(-region.outline[i].y)}),
        list({symbol_atom("layer"), string_atom(region.layer)}),
        list({symbol_atom("subclass"), number_atom(0), number_atom(197)}),
        list({symbol_atom("subclass_des"), string_atom("Board Geometry"), string_atom(region.layer)}),
        list({symbol_atom("width"), number_atom(0)})};
    if (const auto stamp = derived_stamp(region.source_stamp, std::to_string(i)); stamp && !stamp->empty())
      fields.push_back(list({symbol_atom("tstamp"), source_stamp_atom(*stamp)}));
    nodes.push_back(list(std::move(fields)));
  }
  return nodes;
}
}  // namespace disa_converter::detail
