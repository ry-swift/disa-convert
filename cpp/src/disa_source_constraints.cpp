#include "disa_source_constraints.hpp"
#include "disa_tolerance.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_symbol_attachment.hpp"
#include "disa_compatibility.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace disa_converter::detail {
std::vector<DisaXmlDiagnostic> validate_source_constraints(
    const DisaXmlDocument& doc, std::size_t node, std::string_view owner,
    ArrayView<std::string> names) {
  std::vector<DisaXmlDiagnostic> out;
  if (owner == "Symbol" || owner == "Footprint" || owner == "PadStack" || owner == "PadShape")
    out = validate_disa_tolerances(doc, node, names);
  if (owner == "SymbolAttachment") out = validate_symbol_attachment(doc, node, names);
  const auto fail = [&](std::string code, std::string message) {
    out.push_back({"blocking", std::move(code), std::move(message), doc.nodes[node].path});
  };
  const auto count = [&](std::string_view field) {
    return disa_xml_children(doc, node, field, names).size();
  };
  const auto number = [&](std::string_view field) {
    return disa_xml_number(doc, node, field, names);
  };
  if (owner == "Pin") {
    const auto id = disa_xml_text(doc, node, "ID", names).value_or("?");
    for (const auto field : {"ElectricalType", "Location", "PinLength", "Rotation"})
      if (count(field) == 0)
        fail("MISSING_REQUIRED_DISA_FIELD", "对象 " + id + ": 缺少必需字段 Pin." + field);
    constexpr double tau = 6.28318530717958647692;
    if (const auto length = number("PinLength"); length && std::isfinite(*length)) {
      if (*length < 0) fail("INVALID_DISA_GEOMETRY", "Pin.PinLength 不得为负");
      else if (*length == 0) out.push_back({"warning", "DISA_ZERO_LENGTH_PIN",
          "零长度引脚按点连接保留原位置、编号和电气类型，不补造引脚长度", doc.nodes[node].path});
    }
    if (const auto rotation = number("Rotation"); rotation && std::isfinite(*rotation) &&
        (*rotation < -tau || *rotation > tau))
      fail("INVALID_DISA_GEOMETRY", "Pin.Rotation 必须在 [-2π, 2π] 内");
  }
  if ((owner == "BezierCurve2D" && count("ControlPoint") < 2) ||
      (owner == "Polycurve2D" && count("Curve") == 0) ||
      (owner == "Drill" && count("DrillArray") == 0))
    fail("INVALID_DISA_CARDINALITY", std::string(owner) + " 缺少正文要求的组成项");
  if (owner == "Text2D" && count("InvertedExpansion") != 0 && count("InvertedExpansion") != 4)
    fail("INVALID_DISA_CARDINALITY", "反相文本扩展必须省略或同时给出四个值");
  if (owner == "NGON") {
    const auto sides = number("Sides");
    if (!sides || *sides < 3 || *sides > 100 || std::floor(*sides) != *sides)
      fail("INVALID_DISA_GEOMETRY", "正多边形边数必须是三到一百的整数");
  }
  if (owner == "Donut") {
    const auto inner = number("InnerRadius"), outer = number("OuterRadius");
    if (!inner || !outer || *inner <= 0 || *outer <= *inner)
      fail("INVALID_DISA_GEOMETRY", "圆环必须满足外半径大于内半径且内半径大于零");
  }
  if (owner == "Arc2D" || owner == "EllipticArc2D") {
    constexpr double tau = 6.28318530717958647692;
    const auto start = number("StartAngle"), end = number("EndAngle");
    try {
      if (!start || !end) throw std::runtime_error("圆弧缺少起始角或终止角");
      const auto radius = owner == "Arc2D" ? number("Radius").value_or(0) :
          std::max(number("RadiusX").value_or(0), number("RadiusY").value_or(0));
      Point2D center;
      if (const auto points = disa_xml_children(doc, node, "CenterPoint", names); !points.empty())
        center = {disa_xml_number(doc, points.front(), "X", names).value_or(0),
                  disa_xml_number(doc, points.front(), "Y", names).value_or(0)};
      (void)normalize_arc_angles(*start, *end, radius, center);
      if (*end < *start || std::abs(*start) > tau || std::abs(*end) > tau)
        out.push_back({"warning", "DISA_LEGACY_COMPATIBILITY",
            "历史圆弧按原始有向扫角兼容，越界角仅整体平移整数周；不符合标准逆时针角范围约束",
            doc.nodes[node].path});
    } catch (const GeometryPrecisionLimit& error) { fail("TARGET_PRECISION_LIMIT", error.what()); }
    catch (const std::exception& error) { fail("INVALID_DISA_GEOMETRY", error.what()); }
  }
  if (owner == "Rectangle") {
    if (inactive_rectangle_chamfer(doc, node, names) &&
        (number("ChamferX").value_or(0) < 0 || number("ChamferY").value_or(0) < 0))
      out.push_back({"warning", "DISA_INACTIVE_CHAMFER",
          "零尺寸且无角类型的占位矩形不使用负倒角，投影为0", doc.nodes[node].path});
    DisaSymbolRectangleRecord rectangle{};
    rectangle.width = number("Width").value_or(0);
    rectangle.height = number("Height").value_or(0);
    rectangle.chamfer_x = compatible_rectangle_chamfer(doc, node, "ChamferX", names);
    rectangle.chamfer_y = compatible_rectangle_chamfer(doc, node, "ChamferY", names);
    rectangle.corners = read_rectangle_corners(doc, node, names);
    try { validate_rectangle_chamfer(rectangle); }
    catch (const std::exception& error) { fail("INVALID_DISA_GEOMETRY", error.what()); }
  }
  if (owner == "FontSubsetting") {
    for (const auto field : {"Width", "Height"})
      if (const auto value = number(field); value && *value <= 0)
        fail("INVALID_DISA_GEOMETRY", "内嵌字形宽高须大于零，以正文约束为准");
  }
  if (owner == "Symbol") {
    std::set<std::pair<std::string, std::string>> parts;
    for (const auto part : disa_xml_children(doc, node, "SubPart", names)) {
      const auto name = disa_xml_text(doc, part, "Name", names).value_or("");
      const auto mode = disa_xml_text(doc, part, "Mode", names).value_or("");
      if (!parts.emplace(name, mode).second)
        fail("INVALID_DISA_CARDINALITY", "同一符号的子件名称与模式组合不得重复");
    }
  }
  return out;
}
}
