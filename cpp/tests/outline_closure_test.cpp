#include "disa_converter/footprint.hpp"
#include "../src/disa_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

using namespace disa_converter;
namespace {
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

bool diagnosed(const std::vector<FootprintDiagnostic>& diagnostics, const std::string& code) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) { return d.code == code; });
}

DisaFootprintRecordSet source_records() {
  DisaFootprintRecordSet records;
  records.footprints.push_back({.id = "f", .name = "outline", .shapes = {"drawing"}});
  records.lines.push_back({.id = "drawing", .layer = "ComponentOutlineLayer", .shape = "loop", .width = 0.0508});
  // 保留实际源参数中的偏心圆弧与零长锚点，避免测试先把残差修成严格闭环。
  records.arcs = {
      {.id = "g51", .center = {5.1255710786790584e-14, -5.119592749735952e-14},
       .radius = 2.4993599999999487, .start_angle = 2.0834201161438228e-14, .end_angle = -1.5707963267949174},
      {.id = "g52", .center = {-5.119592749735952e-14, -5.1255710786790584e-14},
       .radius = 2.4993599999999487, .start_angle = 4.712388980384711, .end_angle = 3.1415926535897727},
      {.id = "g54", .center = {-5.1255710786790584e-14, 5.119592749735952e-14},
       .radius = 2.4993599999999487, .start_angle = 3.1415926535898135, .end_angle = 1.570796326794876},
      {.id = "g55", .center = {5.119592749735952e-14, 5.1255710786790584e-14},
       .radius = 2.4993599999999487, .start_angle = 1.5707963267949174, .end_angle = -2.0834201161438228e-14}};
  records.line_segments = {
      {.id = "g53", .start = {-2.4993600000000002, 0}, .end = {-2.4993600000000002, 0}},
      {.id = "g56", .start = {2.4993600000000002, 0}, .end = {2.4993600000000002, 0}}};
  records.polycurves.push_back({.id = "loop", .curves = {"g51", "g52", "g53", "g54", "g55", "g56"}});
  return records;
}

FootprintPackageIR converted(const DisaFootprintRecordSet& records, bool normalized = true) {
  std::vector<FootprintDiagnostic> diagnostics;
  const auto result = footprint_package_from_disa_records(records, diagnostics, 4096);
  require(std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
    return d.severity == "blocking";
  }), "界内轮廓计算残差必须可规范化");
  require(diagnosed(diagnostics, "FOOTPRINT_CLOSURE_NORMALIZED") == normalized, "仅兼容规范化路径必须新增告警");
  const auto& lines = result.footprints.at(0).lines;
  require(!lines.empty() && lines.front().start.x == lines.back().end.x &&
      lines.front().start.y == lines.back().end.y, "输出轮廓必须严格闭合");
  if (normalized) {
    const auto warning = std::find_if(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.code == "FOOTPRINT_CLOSURE_NORMALIZED";
    });
    require(warning->path == "$.FootprintLine.drawing" && warning->message.find("e-") != std::string::npos,
        "规范化告警须绑定源图形并保留微小误差的有效位");
  }
  return result;
}

void rejected(const DisaFootprintRecordSet& records) {
  std::vector<FootprintDiagnostic> diagnostics;
  footprint_package_from_disa_records(records, diagnostics, 4096);
  require(diagnosed(diagnostics, "TARGET_PRECISION_LIMIT"), "不具备有界兼容资格的开口仍须精度拒绝");
}

void real_parameters_and_scope() {
  auto records = source_records();
  converted(records);
  for (const auto* layer : {"ComponentBodyLayer", "ComponentCavityLayer", "PinSolderingLayer"}) {
    records.lines.front().layer = layer;
    converted(records);
  }
  require(records.arcs.front().start_angle == 2.0834201161438228e-14 &&
      records.line_segments.back().end.x == 2.4993600000000002, "不得改写共享源几何");
  records.lines.front().layer = "DocumentLayer";
  rejected(records);
  records.lines.front().layer = "TopSilkscreenLayer";
  converted(records, false);  // 已批准的丝印笔画接缝使用独立告警，不能误作轮廓层规范化。
  records.lines.front().layer = "ComponentOutlineLayer";
  records.arcs.front().start_angle += 1e-10;
  rejected(records);
  records = source_records();
  records.footprints.push_back({.id = "other", .name = "other", .shapes = {"open"}});
  records.lines.push_back({.id = "open", .layer = "DocumentLayer", .shape = "loop", .width = 0.0508});
  std::vector<FootprintDiagnostic> diagnostics;
  const auto package = footprint_package_from_disa_records(records, diagnostics, 4096);
  require(!package.footprints.at(0).lines.empty() && package.footprints.at(1).lines.empty() &&
      diagnosed(diagnostics, "TARGET_PRECISION_LIMIT"), "共享曲线在普通层实例中不得被连带闭合");
}

void exact_anchors_and_reverse_seam() {
  constexpr double pi = 3.14159265358979323846;
  auto records = source_records();
  records.arcs = {{.id = "arc", .center = {0, 0}, .radius = 1,
      .start_angle = pi + 1e-15, .end_angle = 0}};
  records.line_segments = {{.id = "line", .start = {1, 0}, .end = {-1, 0}}};
  records.polycurves.front().curves = {"arc", "line"};
  const auto reverse = converted(records);
  const auto& lines = reverse.footprints.front().lines;
  require(lines.front().start.x == -1 && lines.front().start.y == 0 &&
      lines.back().end.x == -1 && lines.back().end.y == 0, "应移动计算首点，精确Line末锚点保持");
  records.arcs.front().start_angle = pi;
  converted(records, false);
  records.polycurves.front().curves = {"line", "arc"};
  records.arcs.front().end_angle = 2 * pi;
  records.line_segments.front().start.y = 1e-16;
  records.line_segments.push_back({.id = "start", .start = {1, 1e-16}, .end = {1, 1e-16}});
  records.polycurves.front().curves = {"start", "line", "arc"};
  const auto cardinal = converted(records);
  require(cardinal.footprints.front().lines.back().end.y == 1e-16,
      "闭合实例的基准角派生端点也须对齐显式Line锚，不能移动源直线");
  records.line_segments.front().start.y = 0;
  records.line_segments.back().start.y = records.line_segments.back().end.y = 0;
  records.arcs.front().end_angle = 2 * pi - 1e-14;
  const auto anchored = converted(records);
  require(anchored.footprints.front().lines.front().start.y == 0,
      "起始零长Line留下的精确锚点不得随计算端移动");

  records.beziers.push_back({.id = "bezier", .points = {{0, 0}, {1, 0}, {1, 1}, {0, 1e-16}}});
  records.lines.front().shape = "bezier";
  rejected(records);
  records.lines.front().shape = "arc";
  records.arcs.front().start_angle = 0;
  records.arcs.front().end_angle = 2 * pi - 1e-13;
  rejected(records);
}

void machine_boundary_and_nonzero_edges() {
  const auto bound = 64 * std::numeric_limits<double>::epsilon();
  std::vector<Point2D> at_bound{{1, 0}, {0, 1}, {1 + bound, 0}};
  require(detail::snap_computed_ring_endpoints(at_bound, 1), "机器误差界内接缝应能吸附");
  std::vector<Point2D> outside{{1, 0}, {0, 1}, {1 + 66 * std::numeric_limits<double>::epsilon(), 0}};
  require(!detail::snap_computed_ring_endpoints(outside, 1), "机器误差界外接缝不能吸附");
  std::vector<Point2D> collapsed_end{{0, 0}, {0, 0}, {1e-15, 0}};
  require(!detail::snap_computed_ring_endpoints(collapsed_end, 1), "吸附不得压塌真实非零末边");
  std::vector<Point2D> collapsed_start{{1e-15, 0}, {0, 0}, {0, 0}};
  require(!detail::snap_computed_ring_endpoints(collapsed_start, 1, true), "吸附不得压塌真实非零首边");
}

void required_layers_reject_real_openings() {
  auto records = source_records();
  records.arcs.clear();
  records.line_segments = {{.id = "first", .start = {0, 0}, .end = {1, 0}},
      {.id = "second", .start = {1, 0}, .end = {0, 0.01}}};
  records.polycurves.front().curves = {"first", "second"};
  for (const auto* layer : {"ComponentBodyLayer", "ComponentOutlineLayer", "ComponentCavityLayer", "PinSolderingLayer"}) {
    records.lines.front().layer = layer;
    std::vector<FootprintDiagnostic> diagnostics;
    const auto result = footprint_package_from_disa_records(records, diagnostics, 4096);
    require(diagnosed(diagnostics, "INVALID_FOOTPRINT_GEOMETRY") && result.footprints.front().lines.empty(),
        "四个必闭合层均须拒绝明确的源开口");
  }
  records.lines.front().layer = "DocumentLayer";
  std::vector<FootprintDiagnostic> diagnostics;
  const auto result = footprint_package_from_disa_records(records, diagnostics, 4096);
  require(result.footprints.front().lines.size() == 2 && std::none_of(diagnostics.begin(), diagnostics.end(),
      [](const auto& d) { return d.severity == "blocking"; }), "普通图形层仍可表达真实开放折线");
  records.line_segments.back().start.x += 5e-10;
  diagnostics.clear();
  footprint_package_from_disa_records(records, diagnostics, 4096);
  require(diagnosed(diagnostics, "INVALID_FOOTPRINT_GEOMETRY"), "精确源接点的微小断口不能被连续性阈值吞掉");
}
}  // namespace

int main() {
  try {
    real_parameters_and_scope();
    exact_anchors_and_reverse_seam();
    machine_boundary_and_nonzero_edges();
    required_layers_reject_real_openings();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
