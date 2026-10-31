#include "../src/footprint_thermal_geometry.hpp"
#include "../src/disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;
constexpr double pi = 3.14159265358979323846;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
struct Fixture {
  DisaFootprintRecordSet records;
  DisaPadShapeRecord shape{"thermal", {}};
  std::vector<FootprintDiagnostic> diagnostics;
  void rectangle(std::string id, double x, double y, double width = 1, double height = 1) {
    const std::vector<Point2D> points{{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}, {x, y}};
    DisaPolycurveRecord loop{id + "_loop", {}};
    for (std::size_t i = 1; i < points.size(); ++i) {
      const auto name = id + "_" + std::to_string(i);
      records.line_segments.push_back({name, points[i - 1], points[i]});
      loop.curves.push_back(name);
    }
    records.polycurves.push_back(loop);
    records.polygons.push_back({id, loop.id, {}});
    shape.shapes.push_back(id);
  }
  void arc_sector() {
    records.line_segments = {{"left", {-0.7071, 0.7071}, {-1.4142, 1.4142}},
                            {"right", {1.4142, 1.4142}, {0.7071, 0.7071}}};
    records.arcs = {{"outer", {}, 2, pi / 4, 3 * pi / 4}, {"inner", {}, 1, pi / 4, 3 * pi / 4}};
    records.polycurves = {{"nested", {"outer", "right"}}, {"loop", {"left", "nested", "inner"}}};
    records.polygons = {{"sector", "loop", {}}};
    shape.shapes = {"sector"};
  }
  std::optional<FootprintPadShapeIR> run(std::size_t segments = 4096) {
    DisaSymbolMaps maps;
    maps.max_curve_segments = segments;
    for (const auto& r : records.line_segments) maps.line_segments.emplace(r.id, &r);
    for (const auto& r : records.arcs) maps.arcs.emplace(r.id, &r);
    for (const auto& r : records.polycurves) maps.polycurves.emplace(r.id, &r);
    diagnostics.clear();
    return project_thermal_pad_shape(shape, records, maps, diagnostics);
  }
  void rejected(const char* code, std::size_t segments = 4096) {
    require(!run(segments), "不确定或非法热焊轮廓不能成功");
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) {
      return d.severity == "blocking" && d.code == code && d.path == "$.PadShape.thermal";
    }), "热焊拒绝必须保留诊断码及源形状归属");
  }
};
void separate_straight_contours() {
  Fixture fixture;
  fixture.rectangle("first", 0, 0);
  fixture.rectangle("second", 3, 0);
  // 一条边倒向只能改变遍历方向，不能连桥或改变源段顺序。
  std::swap(fixture.records.line_segments[2].start, fixture.records.line_segments[2].end);
  const auto result = fixture.run();
  require(result && result->shape == "custom" && result->source_id == "thermal" && result->outline.empty(),
          "多片热焊必须使用独立轮廓字段");
  require(result->contours.size() == 2 && result->contours[0].size() == 5 && result->contours[1].size() == 5,
          "两片真实闭环不得丢片或连桥");
  require(result->size.x == 4 && result->size.y == 1 && result->offset.x == 2 && result->offset.y == 0.5,
          "热焊整体包围盒与中心必须保留");
  require(result->approximation_error_mm == 0, "纯直线不能增加形状近似误差");
  require(fixture.diagnostics.size() == 1 && fixture.diagnostics[0].code == "FOOTPRINT_THERMAL_COMPATIBILITY",
          "自定义热焊必须明确兼容告警");
}
void reversed_arc_and_rounding_seams() {
  Fixture fixture;
  fixture.arc_sector();
  const auto result = fixture.run();
  require(result && result->contours.size() == 1 && result->approximation_error_mm == 0.00035,
          "反向圆弧及有界小数端点偏差应能形成闭环");
  const auto& ring = result->contours.front();
  for (const auto& line : fixture.records.line_segments) {
    for (const auto anchor : {line.start, line.end})
      require(std::any_of(ring.begin(), ring.end(), [&](auto p) { return p.x == anchor.x && p.y == anchor.y; }),
              "显式直线端点不得移动");
  }
  require(std::any_of(ring.begin(), ring.end(), [](auto p) { return p.y > 1.99; }),
          "反向圆弧须保留原扫过轨迹，不能变成弦");
  fixture.records.line_segments[0].end.x -= 0.0003;
  fixture.rejected("TARGET_SEMANTICS_UNCONFIRMED");

  Fixture circle;
  circle.records.arcs = {{"a", {}, 1, 0, 2 * pi}};
  circle.records.polygons = {{"p", "a", {}}};
  circle.shape.shapes = {"p"};
  require(circle.run().has_value(), "等价的整环反向不能误判为两个不同解");
  circle.records.arcs[0].radius = 0.0001;
  require(circle.run().has_value(), "单圆弧构成的合法小整圆不应被复合曲线净距规则误拒绝");
  Fixture close;
  close.arc_sector();
  close.rectangle("near", -0.1, 2.0004, 0.2, 0.1);
  close.rejected("TARGET_SEMANTICS_UNCONFIRMED");
}
void source_arc_self_tangency_is_rejected() {
  Fixture tangent;
  tangent.records.arcs = {{"arc", {0, 1.04}, 1.04, pi, 2 * pi}};
  tangent.records.line_segments = {{"right", {1.04, 1.04}, {1.04, 0}},
                                  {"bottom", {1.04, 0}, {-1.04, 0}},
                                  {"left", {-1.04, 0}, {-1.04, 1.04}}};
  tangent.records.polycurves = {{"loop", {"arc", "right", "bottom", "left"}}};
  tangent.records.polygons = {{"p", "loop", {}}};
  tangent.shape.shapes = {"p"};
  // 75段弦产生约0.000228mm假桥；加密采样不能替代源拓扑证明。
  tangent.rejected("TARGET_SEMANTICS_UNCONFIRMED");
  tangent.records.line_segments[0].end.y = -0.001;
  tangent.records.line_segments[1].start.y = tangent.records.line_segments[1].end.y = -0.001;
  tangent.records.line_segments[2].start.y = -0.001;
  require(tangent.run().has_value(), "有足够净距的合法圆弧连接角应保留");
}
void gaps_holes_overlaps_and_budget() {
  Fixture line_gap;
  line_gap.rectangle("p", 0, 0);
  line_gap.records.line_segments[1].start.x += 0.00001;
  line_gap.rejected("TARGET_SEMANTICS_UNCONFIRMED");
  Fixture hole;
  hole.rectangle("p", 0, 0);
  hole.records.polygons[0].holes = {"hole"};
  hole.rejected("TARGET_SEMANTICS_UNCONFIRMED");
  for (const double x : {0.5, 1.0}) {
    Fixture overlap;
    overlap.rectangle("p", 0, 0);
    overlap.rectangle("q", x, 0);
    overlap.rejected("TARGET_SEMANTICS_UNCONFIRMED");
  }
  Fixture nested;
  nested.rectangle("p", 0, 0, 3, 3);
  nested.rectangle("q", 1, 1);
  nested.rejected("TARGET_SEMANTICS_UNCONFIRMED");
  Fixture rounded_touch;
  rounded_touch.rectangle("p", 0, 0);
  rounded_touch.rectangle("q", 1.0000004, 0);
  rounded_touch.rejected("TARGET_PRECISION_LIMIT");
  Fixture budget;
  budget.rectangle("p", 0, 0);
  budget.rectangle("q", 3, 0);
  budget.rejected("RESOURCE_LIMIT_EXCEEDED", 7);
  budget.arc_sector();
  budget.rejected("RESOURCE_LIMIT_EXCEEDED", 8);
  std::size_t work = 1;
  bool limited = false;
  try { validate_thermal_contours({{{0, 0}, {1, 0}, {0, 1}, {0, 0}}}, work); }
  catch (const GeometryResourceLimit&) { limited = true; }
  require(limited, "共享拓扑工作预算必须生效");
}
}  // namespace

int main() {
  try { separate_straight_contours(); reversed_arc_and_rounding_seams(); source_arc_self_tangency_is_rejected();
        gaps_holes_overlaps_and_budget(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "多片热焊轮廓兼容测试通过\n";
  return 0;
}
