#include "disa_converter/footprint.hpp"
#include "../src/disa_curve_closure.hpp"
#include "../src/disa_geometry.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace disa_converter;
using namespace disa_converter::detail;
namespace {
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
template <typename Exception, typename Function>
void rejected(Function action, const char* message) {
  try { action(); }
  catch (const Exception&) { return; }
  throw std::runtime_error(message);
}

void junctions_keep_exact_anchors() {
  std::vector<Point2D> points{{0, 0}, {1, 0}};
  const std::vector<Point2D> exact{{1 + 5e-10, 0}, {2, 1}};
  rejected<std::runtime_error>([&] { append_connected(points, exact, 4096); },
      "精确曲线断点不能借固定距离阈值被吞掉");
  points.back().y = 1e-16;
  const std::vector<Point2D> line{{1, 0}, {2, 1}};
  append_connected(points, line, 4096, false, 1);
  require(points[1].x == 1 && points[1].y == 0, "计算末点须对齐后段精确锚点");
  points = {{0, 0}, {1, 0}};
  rejected<GeometryPrecisionLimit>([&] { append_connected(points, exact, 4096, false, 1e6, 1); },
      "不能借前段大尺度放宽后段计算首点的误差界");
  points = {{0, 0}, {0, 0}, {1e-15, 0}};
  require(!snap_computed_ring_endpoints(points, 1), "吸附不能压塌非零末边");
  points = {{1e-15, 0}, {0, 0}, {0, 0}};
  require(!snap_computed_ring_endpoints(points, 1, true), "吸附不能压塌非零首边");
}

void strict_loops_and_auto_faces_differ() {
  constexpr double pi = 3.14159265358979323846;
  DisaFootprintRecordSet records;
  records.line_segments = {{.id = "line", .start = {1, 0}, .end = {-1, 0}},
      {.id = "tail", .start = {1, 0}, .end = {1, 0}}};
  records.arcs = {{.id = "arc", .center = {0, 0}, .radius = 1, .start_angle = pi, .end_angle = 2 * pi}};
  records.polycurves = {{.id = "loop", .curves = {"line", "arc"}}};
  DisaSymbolMaps maps;
  for (const auto& line : records.line_segments) maps.line_segments.emplace(line.id, &line);
  maps.arcs.emplace("arc", &records.arcs.front());
  maps.polycurves.emplace("loop", &records.polycurves.front());
  auto points = sample_symbol_curve("loop", maps, 4096);
  std::size_t work = kGeometryMaxWork;
  const auto result = normalize_curve_closure(points, "loop", maps, work);
  require(!result.normalized && points.front().x == points.back().x && points.front().y == points.back().y,
      "严格源闭环须修正计算残差但不报告近闭合兼容");
  records.polycurves.front().curves.push_back("tail");
  points = sample_symbol_curve("loop", maps, 4096);
  work = kGeometryMaxWork;
  require(!curve_endpoint("loop", maps, work, false).computed_scale && points.back().y == 0,
      "末零长Line必须留下精确采样锚点，不能再报告可移动计算末点");

  records.line_segments.front().start.y = 0.01;
  records.polycurves.front().curves = {"line", "arc"};
  points = {{1, 0.01}, {-1, 0}, {1, 0}};
  work = kGeometryMaxWork;
  normalize_curve_closure(points, "loop", maps, work, CurveClosurePolicy::AutoCloseFace);
  require(points.front().y == 0.01 && points.back().y == 0, "面上下文须保留源精确开口交给标准补边");
  work = kGeometryMaxWork;
  rejected<std::runtime_error>([&] {
    normalize_curve_closure(points, "loop", maps, work, CurveClosurePolicy::RequireClosed);
  }, "轮廓线不能借面的自动补边许可接受精确开口");
}

void open_arc_collision_is_not_a_loop() {
  constexpr double tau = 6.28318530717958647692;
  rejected<GeometryPrecisionLimit>([&] { sample_arc({1e6, 1e6}, 1, 0, tau - 1e-11, 4096); },
      "非整周圆弧的计算端点碰撞必须拒绝");
}

void internal_proven_anchors_cannot_conflict() {
  constexpr double half_pi = 1.57079632679489661923;
  const auto offset = std::ldexp(1.0, -48);
  DisaFootprintRecordSet records;
  records.arcs = {
      {.id = "a", .center = {0, 0}, .radius = 1, .start_angle = -half_pi, .end_angle = 0},
      {.id = "b", .center = {offset, 0}, .radius = 1, .start_angle = 0, .end_angle = half_pi}};
  records.line_segments = {{.id = "line", .start = {1 + offset, 0}, .end = {2, 1}}};
  records.polycurves = {{.id = "chain", .curves = {"a", "b"}}};
  DisaSymbolMaps maps;
  for (const auto& arc : records.arcs) maps.arcs.emplace(arc.id, &arc);
  maps.line_segments.emplace("line", &records.line_segments.front());
  maps.polycurves.emplace("chain", &records.polycurves.front());
  rejected<std::runtime_error>([&] { sample_symbol_curve("chain", maps, 4096); },
      "相邻圆弧可证源锚冲突不能借机器误差界拼接");
  bool normalized = false;
  require(!sample_symbol_curve("chain", maps, 4096, 0, nullptr, &normalized).empty() && normalized,
      "声明闭合的实例应在原机器误差界内兼容派生锚点差异");
  records.arcs.back().center.x = 1e-10;
  rejected<GeometryPrecisionLimit>([&] {
    sample_symbol_curve("chain", maps, 4096, 0, nullptr, &normalized);
  }, "闭合实例也不能扩展既有机器误差界");
  records.arcs.back().center.x = offset;
  records.polycurves.front().curves = {"a", "line"};
  rejected<std::runtime_error>([&] { sample_symbol_curve("chain", maps, 4096); },
      "圆弧与精确Line的可证源锚冲突必须拒绝");
  normalized = false;
  const auto compatible = sample_symbol_curve("chain", maps, 4096, 0, nullptr, &normalized);
  require(normalized && compatible[compatible.size() - 2].x == 1 + offset,
      "闭合实例必须保留Line显式锚点而移动派生圆弧端点");
  records.line_segments.front().start.x = 1;
  require(!sample_symbol_curve("chain", maps, 4096).empty(), "相同可证源锚仍应正常拼接");
}
}  // namespace

int main() {
  try {
    junctions_keep_exact_anchors();
    strict_loops_and_auto_faces_differ();
    open_arc_collision_is_not_a_loop();
    internal_proven_anchors_cannot_conflict();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
