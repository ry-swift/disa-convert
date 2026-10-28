#include "../src/disa_geometry.hpp"
#include "../src/footprint_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

template <typename F>
void resource_failure(F operation) {
  try { operation(); }
  catch (const GeometryResourceLimit&) { return; }
  throw std::runtime_error("预算超限必须抛出资源诊断对应的异常");
}

void degenerate_rectangles() {
  const auto corners = rectangle_corners({2, 3}, 0, 1, std::acos(-1.0) / 2);
  require(corners[0].x == 2 && corners[0].y == 3, "零宽矩形必须保留旋转原点");
  require(std::abs(corners[2].x - 3) < 1e-12 && std::abs(corners[2].y - 3) < 1e-12,
          "零宽矩形必须退化到正确的旋转线段");
  for (const auto point : rectangle_corners({2, 3}, 0, 0, 1))
    require(point.x == 2 && point.y == 3, "零宽高矩形必须退化到原点");
}

void high_degree_and_work_limits() {
  std::vector<Point2D> controls;
  for (std::size_t i = 0; i < 65; ++i) controls.push_back({static_cast<double>(i) / 64, 0});
  const auto line = sample_bezier(controls, 1);
  require(line.size() == 2 && line.front().x == 0 && line.back().x == 1,
          "65个共线控制点必须在一段预算内精确转换");
  for (std::size_t i = 0; i < controls.size(); ++i) {
    const auto t = static_cast<double>(i) / 64;
    controls[i].y = 4 * t * (1 - t);
  }
  require(sample_bezier(controls).size() > 2, "高阶非直线Bezier必须完成自适应采样");
  resource_failure([&] { (void)sample_bezier(controls, 1); });

  controls.assign(4097, {0.5, 1});
  controls.front() = {0, 0}; controls.back() = {1, 0};
  resource_failure([&] { (void)sample_bezier(controls); });
}

void request_limits_do_not_leak() {
  const auto sample = [](std::size_t limit) { return sample_arc({}, 1, 0, 2 * std::acos(-1.0), limit); };
  resource_failure([&] { (void)sample(64); });
  require(sample(128).size() > 64, "增大请求预算必须允许更多曲线段");
  resource_failure([&] { (void)sample(64); });
  resource_failure([] { (void)sample_arc({}, 1, 0, 1, 0); });
  resource_failure([] { (void)sample_arc({}, 1, 0, 1, kMaxCurveSegments + 1); });
  std::vector<Point2D> joined{{0, 0}, {1, 0}};
  const std::vector<Point2D> segment{{1, 0}, {2, 0}};
  resource_failure([&] { append_connected(joined, segment, 1); });
  require(joined.size() == 2, "组合曲线超限不能部分追加");
  const std::vector<Point2D> zero_line{{1, 0}, {1, 0}};
  append_connected(joined, zero_line, 1, true);
  require(joined.size() == 2, "预算恰满时源零长Line不能占用新段数");
  const std::vector<Point2D> displaced_zero{{1.0000000001, 0}, {1.0000000001, 0}};
  try {
    append_connected(joined, displaced_zero, 1, true);
    throw std::runtime_error("精确前端后的偏离源零点不得被固定连续性阈值吞掉");
  } catch (const GeometryPrecisionLimit&) {}
  require(joined.size() == 2 && joined.back().x == 1,
      "无法证实的源零点必须在修改组合曲线前失败");
  try {
    append_connected(joined, displaced_zero, 1, true, 1.0);
    throw std::runtime_error("超过圆弧机器误差界的偏离源零点仍须拒绝");
  } catch (const GeometryPrecisionLimit&) {}
  std::vector<Point2D> computed{{0, 0}, {1, -1e-15}};
  append_connected(computed, zero_line, 1, true, 1.0);
  require(computed.size() == 2 && computed.back().y == -1e-15,
      "有计算来源且误差界内的零长源点可省略，不能插边或改动已有末点");
  std::vector<Point2D> anchored;
  append_connected(anchored, zero_line, 1, true);
  require(anchored.size() == 1, "首个源零长Line只保留来源锚点");
  append_connected(anchored, segment, 1);
  require(anchored.size() == 2 && anchored.front().x == 1 && anchored.back().x == 2,
      "保留锚点不能额外消耗真实一段的预算");
}

void footprint_closure_preserves_segment_and_depth_budgets() {
  constexpr double pi = 3.14159265358979323846;
  DisaSymbolLineSegmentRecord line{.id = "line", .start = {1, 0}, .end = {-1, 0}};
  DisaSymbolArcRecord arc{.id = "arc", .center = {0, 0}, .radius = 1, .start_angle = pi, .end_angle = 2 * pi};
  DisaSymbolPolycurveRecord loop{.id = "loop", .curves = {"line", "arc"}};
  DisaSymbolMaps maps;
  maps.line_segments.emplace(line.id, &line);
  maps.arcs.emplace(arc.id, &arc);
  maps.polycurves.emplace(loop.id, &loop);
  const auto exact_budget = sample_arc(arc.center, arc.radius, arc.start_angle, arc.end_angle).size();
  const auto run = [&](const std::string& id, std::size_t limit, bool succeeds) {
    FootprintIR footprint;
    std::vector<FootprintDiagnostic> diagnostics;
    std::size_t identity_bytes = 0;
    append_footprint_curve_lines(footprint, id, maps, "drawing", std::nullopt, "DocumentLayer", 0.1,
        diagnostics, limit, identity_bytes);
    const auto resource = std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.code == "RESOURCE_LIMIT_EXCEEDED";
    });
    require(succeeds ? !resource && footprint.lines.size() == exact_budget : resource && footprint.lines.empty(),
        "闭环端点修正不能增加线段、放宽预算或在失败时遗留部分图元");
  };
  run("loop", exact_budget, true);
  run("loop", exact_budget - 1, false);
  std::vector<DisaSymbolPolycurveRecord> nested;
  nested.reserve(128);
  for (std::size_t i = 0; i < 128; ++i)
    nested.push_back({.id = "nested-" + std::to_string(i), .curves = {i == 0 ? "loop" : nested.back().id}});
  for (const auto& item : nested) maps.polycurves.emplace(item.id, &item);
  run(nested.back().id, 4096, false);
}
}  // namespace

int main() {
  try {
    degenerate_rectangles(); high_degree_and_work_limits(); request_limits_do_not_leak();
    footprint_closure_preserves_segment_and_depth_budgets();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
