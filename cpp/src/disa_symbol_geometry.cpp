#include "disa_symbol_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_curve_closure.hpp"
#include "disa_symbol_ellipse.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_symbol_fill.hpp"
#include <algorithm>
#include <cmath>

namespace disa_converter::detail {
std::optional<SymbolGraphic> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
    const DisaSymbolMaps& maps, std::vector<DisaDiagnostic>* diagnostics, std::string path,
    std::size_t max_curve_segments) {
  SymbolGraphic graphic;
  bool approximated = false;
  bool point_stroke = false;
  TextGlyphs fill_polygons;
  try {
    const auto arc_graphic = [](const DisaSymbolArcRecord& arc) {
      SymbolGraphic g;
      const auto angles = normalize_arc_angles(arc.start_angle, arc.end_angle, arc.radius, arc.center);
      const auto sweep = angles.sweep;
      if (angles.full_circle) {
        (void)circle_point(arc.center, arc.radius, 0);
        g.kind = "circle"; g.center = arc.center; g.radius = arc.radius;
        return g;
      }
      g.kind = "arc";
      const auto end = angles.start == arc.start_angle ? arc.end_angle : angles.start + sweep;
      g.start = circle_point(arc.center, arc.radius, angles.start);
      g.mid = circle_point(arc.center, arc.radius, (angles.start + end) / 2);
      g.end = circle_point(arc.center, arc.radius, end);
      return g;
    };
    std::size_t point_work = kGeometryMaxWork;
    const auto point = point_curve_center(source.shape, maps, point_work);
    if (point && source.line_width.value_or(0) > 0 &&
        (!source.line_style || source.line_style == "Solid")) {
      graphic.kind = "circle"; graphic.center = point; graphic.radius = *source.line_width / 2;
      point_stroke = true;
    } else if (const auto found = maps.rectangles.find(source.shape); found != maps.rectangles.end()) {
      const auto& r = *found->second;
      const auto corners = rectangle_corners(r.position, r.width, r.height, r.rotation);
      validate_rectangle_chamfer(r);
      if (r.width == 0 && r.height == 0) {
        if (diagnostics) diagnostics->push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED",
            "零宽零高矩形退化为点，尚无已证实的目标点图元", path});
        return std::nullopt;
      }
      if (!rectangle_has_chamfer(r) && r.width > 0 && r.height > 0) {
        std::vector<Point2D> outline(corners.begin(), corners.end());
        outline.push_back(corners.front());
        try { validate_simple_polygon(outline); }
        catch (const GeometryResourceLimit&) { throw; }
        catch (const std::runtime_error& e) {
          throw GeometryPrecisionLimit(std::string("矩形计算或量化不能保留二维轮廓: ") + e.what());
        }
      }
      if (rectangle_has_chamfer(r)) {
        graphic.kind = "polyline";
        graphic.points = rectangle_outline(r, max_curve_segments);
        approximated = std::find(r.corners.begin(), r.corners.end(), DisaRectangleCorner::Elliptic) != r.corners.end();
      } else if (r.width == 0 || r.height == 0) {
        graphic.kind = "polyline";
        graphic.points = {corners[0], corners[2]};
      } else if (std::abs(r.rotation) <= 1e-12) {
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
      auto g = ellipse_graphic(*found->second, diagnostics, path, max_curve_segments);
      if (!g) return std::nullopt;
      graphic = std::move(*g);
    } else if (const auto found = maps.line_segments.find(source.shape); found != maps.line_segments.end()) {
      graphic.kind = "polyline"; graphic.points = {found->second->start, found->second->end};
    } else if (const auto found = maps.arcs.find(source.shape); found != maps.arcs.end()) {
      graphic = arc_graphic(*found->second);
    } else if (maps.elliptic_arcs.contains(source.shape)) {
      graphic.kind = "polyline";
      graphic.points = sample_symbol_curve(source.shape, maps, max_curve_segments);
      approximated = true;
    } else if (const auto found = maps.ngons.find(source.shape); found != maps.ngons.end()) {
      graphic.kind = "polyline";
      graphic.points = ngon_points(*found->second, max_curve_segments);
    } else if (const auto found = maps.beziers.find(source.shape); found != maps.beziers.end()) {
      if (found->second->points.size() == 4) {
        graphic.kind = "bezier"; graphic.points = found->second->points;
      } else {
        graphic.kind = "polyline";
        graphic.points = sample_bezier(found->second->points, max_curve_segments);
        approximated = true;
      }
    } else if (const auto found = maps.polycurves.find(source.shape); found != maps.polycurves.end()) {
      const auto& refs = found->second->curves;
      if (refs.size() == 1 && maps.arcs.contains(refs.front())) graphic = arc_graphic(*maps.arcs.at(refs.front()));
      else {
        graphic.kind = "polyline";
        graphic.points = sample_symbol_curve(source.shape, maps, max_curve_segments);
        approximated = true;
      }
    } else throw std::runtime_error("缺少已支持的几何引用: " + source.shape);
    if (graphic.kind == "circle") validate_target_circle(*graphic.radius);
    else if (graphic.kind == "arc") {
      std::vector<Point2D> points{*graphic.start, *graphic.mid, *graphic.end};
      std::size_t work = kGeometryMaxWork;
      normalize_curve_closure(points, source.shape, maps, work);
      validate_target_polyline(points);
      // 原生三点弧在目标网格上仍须有曲率，非零邻边检查不能发现三点共线。
      points.push_back(points.front());
      try { validate_simple_polygon(points, &work); }
      catch (const GeometryResourceLimit&) { throw; }
      catch (const std::runtime_error& e) {
        throw GeometryPrecisionLimit(std::string("三点圆弧计算或量化不能保留曲率: ") + e.what());
      }
    } else if (graphic.kind == "polyline" || graphic.kind == "bezier") {
      std::size_t work = kGeometryMaxWork;
      normalize_curve_closure(graphic.points, source.shape, maps, work);
      validate_target_polyline(graphic.points);
    }
    fill_polygons = project_symbol_fill(source, maps, max_curve_segments);
  } catch (const GeometryUnsupported& e) {
    if (diagnostics) diagnostics->push_back({"blocking", "TARGET_SEMANTICS_UNCONFIRMED", e.what(), path});
    return std::nullopt;
  } catch (const GeometryPrecisionLimit& e) {
    if (diagnostics) diagnostics->push_back({"blocking", "TARGET_PRECISION_LIMIT", e.what(), path});
    return std::nullopt;
  } catch (const GeometryResourceLimit& e) {
    if (diagnostics) diagnostics->push_back({"blocking", "RESOURCE_LIMIT_EXCEEDED", e.what(), path});
    return std::nullopt;
  } catch (const std::exception& e) {
    if (diagnostics) diagnostics->push_back({"blocking", "INVALID_SYMBOL_GEOMETRY", e.what(), path});
    return std::nullopt;
  }
  if (approximated && diagnostics) diagnostics->push_back({"warning", "SYMBOL_CURVE_APPROXIMATED",
      "曲线转换为折线，总轮廓误差不超过 0.001 mm", path});
  const auto line_visible = source.line_visible;
  if (source.line_width || source.line_style || source.line_visible || !source.line_color.empty()) {
    StrokeStyle stroke;
    stroke.width = line_visible == false ? std::optional<double>(0) : source.line_width;
    if (source.line_style) {
      const auto& style = *source.line_style;
      if (style == "Solid") stroke.type = "solid";
      else if (style == "Dash") stroke.type = "dash";
      else if (style == "Dot") stroke.type = "dot";
      else if (style == "DotDash") stroke.type = "dash_dot";
      else if (style == "Phantom") stroke.type = "dash_dot_dot";
    }
    stroke.visible = line_visible;
    // 目标读取器可能把零线宽恢复为默认值，同时清除轮廓透明度才能保留隐藏语义。
    stroke.color = line_visible == false ? std::vector<double>{0, 0, 0, 0} : source.line_color;
    graphic.stroke = std::move(stroke);
  }
  if (source.fill_style || !source.fill_color.empty() || source.fill_visible) {
    FillStyle fill;
    const bool transparent = source.fill_color.size() == 4 && source.fill_color[3] == 0;
    fill.type = source.fill_visible == false || source.fill_style == "None" || transparent ? "none" : "outline";
    if (fill.type != "none") fill.color = source.fill_color;
    fill.polygons = std::move(fill_polygons);
    graphic.fill = std::move(fill);
  } else graphic.fill = FillStyle{.type = "none", .color = {}};
  if (point_stroke) {
    // 圆盘表示笔画覆盖集合，不能再叠加原线宽造成直径翻倍。
    graphic.stroke = StrokeStyle{.width = 0, .type = "solid", .visible = false, .color = {0, 0, 0, 0}};
    const bool hidden = line_visible == false || (source.line_color.size() == 4 && source.line_color[3] == 0);
    graphic.fill = FillStyle{.type = hidden ? "none" : "outline", .color = hidden ? std::vector<double>{} : source.line_color};
    if (diagnostics) diagnostics->push_back({"warning", "DISA_POINT_STROKE", "正宽零长笔画按实心圆盘表达", path});
  }
  // 隐藏图形仍先走几何校验；零线宽在部分读取器中会回退为默认可见线宽。
  const bool line_hidden = line_visible == false || (source.line_color.size() == 4 && source.line_color[3] == 0);
  const bool fill_hidden = !graphic.fill || graphic.fill->type == "none";
  if (line_hidden && fill_hidden) return std::nullopt;
  return graphic;
}
}  // namespace disa_converter::detail
