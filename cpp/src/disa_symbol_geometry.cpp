#include "disa_symbol_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_symbol_ellipse.hpp"
#include <cmath>

namespace disa_converter::detail {
std::optional<SymbolGraphic> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
    const DisaSymbolMaps& maps, std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  SymbolGraphic graphic;
  bool approximated = false;
  try {
    const auto arc_graphic = [](const DisaSymbolArcRecord& arc) {
      SymbolGraphic g;
      const auto sweep = arc.end_angle - arc.start_angle;
      if (!std::isfinite(sweep) || sweep == 0 || std::abs(sweep) > 2 * 3.14159265358979323846 + 1e-12)
        throw std::runtime_error("圆弧范围非法");
      if (std::abs(std::abs(sweep) - 2 * 3.14159265358979323846) <= 1e-12) {
        (void)circle_point(arc.center, arc.radius, 0);
        g.kind = "circle"; g.center = arc.center; g.radius = arc.radius;
        return g;
      }
      g.kind = "arc";
      g.start = circle_point(arc.center, arc.radius, arc.start_angle);
      g.mid = circle_point(arc.center, arc.radius, (arc.start_angle + arc.end_angle) / 2);
      g.end = circle_point(arc.center, arc.radius, arc.end_angle);
      return g;
    };
    if (const auto found = maps.rectangles.find(source.shape); found != maps.rectangles.end()) {
      const auto& r = *found->second;
      const auto corners = rectangle_corners(r.position, r.width, r.height, r.rotation);
      if (std::abs(r.rotation) <= 1e-12) {
        graphic.kind = "rectangle";
        graphic.start = corners[3]; graphic.end = corners[1];
      } else {
        graphic.kind = "polyline";
        graphic.points.assign(corners.begin(), corners.end());
        graphic.points.push_back(corners.front());
      }
    } else if (const auto found = maps.circles.find(source.shape); found != maps.circles.end()) {
      (void)circle_point(found->second->center, found->second->radius, 0);
      graphic.kind = "circle"; graphic.center = found->second->center; graphic.radius = found->second->radius;
    } else if (const auto found = maps.ellipses.find(source.shape); found != maps.ellipses.end()) {
      auto g = ellipse_graphic(*found->second, diagnostics, path);
      if (!g) return std::nullopt;
      graphic = std::move(*g);
    } else if (const auto found = maps.line_segments.find(source.shape); found != maps.line_segments.end()) {
      graphic.kind = "polyline"; graphic.points = {found->second->start, found->second->end};
    } else if (const auto found = maps.arcs.find(source.shape); found != maps.arcs.end()) {
      graphic = arc_graphic(*found->second);
    } else if (const auto found = maps.beziers.find(source.shape); found != maps.beziers.end()) {
      if (found->second->points.size() == 4) {
        graphic.kind = "bezier"; graphic.points = found->second->points;
      } else {
        graphic.kind = "polyline"; graphic.points = sample_bezier(found->second->points); approximated = true;
      }
    } else if (const auto found = maps.polycurves.find(source.shape); found != maps.polycurves.end()) {
      graphic.kind = "polyline";
      for (const auto& ref : found->second->curves) {
        if (const auto line = maps.line_segments.find(ref); line != maps.line_segments.end()) {
          const std::array<Point2D, 2> points{line->second->start, line->second->end};
          append_connected(graphic.points, points);
        } else if (const auto arc = maps.arcs.find(ref); arc != maps.arcs.end()) {
          if (found->second->curves.size() == 1) { graphic = arc_graphic(*arc->second); break; }
          append_connected(graphic.points, sample_arc(arc->second->center, arc->second->radius,
                                                      arc->second->start_angle, arc->second->end_angle));
          approximated = true;
        } else if (const auto bezier = maps.beziers.find(ref); bezier != maps.beziers.end()) {
          append_connected(graphic.points, sample_bezier(bezier->second->points)); approximated = true;
        } else throw std::runtime_error("组合曲线缺少已支持的引用: " + ref);
      }
      if (graphic.kind == "polyline" && graphic.points.size() < 2) throw std::runtime_error("组合曲线为空");
    } else throw std::runtime_error("缺少已支持的几何引用: " + source.shape);
  } catch (const std::exception& e) {
    if (diagnostics) diagnostics->push_back({"blocking", "INVALID_SYMBOL_GEOMETRY", e.what(), path});
    return std::nullopt;
  }
  if (approximated && diagnostics) diagnostics->push_back({"warning", "SYMBOL_CURVE_APPROXIMATED",
      "曲线转换为折线，总轮廓误差不超过 0.001 mm，最多 4096 段", path});
  // 官方源样式导入在 LineVisible=false 与不透明颜色冲突时仍显示轮廓。
  const bool opaque_line = source.line_color.size() == 4 && source.line_color[3] > 0;
  const auto line_visible = opaque_line ? std::optional<bool>(true) : source.line_visible;
  if (source.line_visible == false && opaque_line && diagnostics)
    diagnostics->push_back({"warning", "SYMBOL_LINE_VISIBILITY_CONFLICT",
        "LineVisible=false 与非透明线色冲突，按官方导入保留轮廓", path});
  if (source.line_width || source.line_style || source.line_visible || !source.line_color.empty()) {
    StrokeStyle stroke;
    stroke.width = line_visible == false ? std::optional<double>(0) : source.line_width;
    if (source.line_style) {
      const auto& style = *source.line_style;
      stroke.type = style == "Solid" ? "solid" : style == "Dash" ? "dash" : style == "Dot" ? "dot" : "dash_dot";
    }
    stroke.visible = line_visible;
    stroke.color = source.line_color;
    graphic.stroke = std::move(stroke);
  }
  if (source.fill_style || !source.fill_color.empty() || source.fill_visible) {
    FillStyle fill;
    const bool transparent = source.fill_color.size() == 4 && source.fill_color[3] == 0;
    fill.type = source.fill_visible == false || source.fill_style == "None" || transparent ? "none" : "outline";
    if (fill.type != "none") fill.color = source.fill_color;
    graphic.fill = std::move(fill);
  } else graphic.fill = FillStyle{.type = "none", .color = {}};
  // 隐藏图形仍先走几何校验；零线宽在部分读取器中会回退为默认可见线宽。
  const bool line_hidden = line_visible == false || (source.line_color.size() == 4 && source.line_color[3] == 0);
  const bool fill_hidden = !graphic.fill || graphic.fill->type == "none";
  if (line_hidden && fill_hidden) return std::nullopt;
  return graphic;
}
}  // namespace disa_converter::detail
