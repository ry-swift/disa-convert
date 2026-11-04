#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

using namespace disa_converter;
namespace {
constexpr double pi = 3.14159265358979323846;
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  for (const auto& item : node.items)
    if (item.is_list() && !item.items.empty() && item.items.front().value == name) return item;
  throw std::runtime_error("目标缺少节点: " + std::string(name));
}
double number(const SExprNode& node, std::size_t index = 1) {
  return std::stod(node.items.at(index).value);
}
void close(double actual, double expected, const std::string& label, double tolerance = 0.000051) {
  require(std::abs(actual - expected) <= tolerance, label + "与独立几何期望不一致");
}
DisaRectangleRecord rectangle(std::string id, Point2D size, Point2D center = {}, double angle = 0) {
  const Point2D half{size.x / 2, -size.y / 2};
  return {std::move(id),
      {center.x - std::cos(angle) * half.x + std::sin(angle) * half.y,
                   center.y - std::sin(angle) * half.x - std::cos(angle) * half.y},
      size.x, size.y, angle};
}
DisaFootprintRecordSet records(Point2D size, bool oval = false, double angle = 0) {
  DisaFootprintRecordSet source;
  source.footprints.push_back({"f", "drill", {"p"}, {}});
  source.pads.push_back({"p", {}, {3, 4}, "1", "s"});
  source.pad_stacks.push_back({"s", "s", "ThroughPad", {{"TopLayer", "shape", {}, {}}},
      DisaDrillRecord{"hole", true, {{0, 0}}, {}, {}}});
  source.pad_shapes.push_back({"shape", {"copper"}});
  source.rectangles.push_back(rectangle("copper", {4, 3}));
  auto hole = rectangle("hole", size, {}, angle);
  if (oval) {
    hole.chamfer_x = hole.chamfer_y = std::min(size.x, size.y) / 2;
    hole.corners.fill(DisaRectangleCorner::Elliptic);
  }
  source.rectangles.push_back(hole);
  return source;
}
FootprintPackageIR project(const DisaFootprintRecordSet& source) {
  std::vector<FootprintDiagnostic> diagnostics;
  auto result = footprint_package_from_disa_records(source, diagnostics);
  require(diagnostics.empty(), diagnostics.empty() ? "" : diagnostics.front().message);
  return result;
}
SExprNode exported(const FootprintPackageIR& package) {
  const auto output = export_gftp(package);
  require(output.ok, output.diagnostics.empty() ? "导出失败" : output.diagnostics.front().message);
  return parse_s_expr_document(output.content).expressions.front();
}
void check_hole(const SExprNode& target, int type, Point2D size, bool plated = true) {
  const auto& stack = child(target, "gpadstack");
  require(child(stack, "type").items.at(1).value == (type == 0 ? "through-pin" : "slot"),
          "栈类型必须由真实孔形决定");
  const auto& hole = child(stack, "drill");
  close(number(child(hole, "type")), type, "原生孔型", 0);
  close(number(child(hole, "size")), std::round(size.x * 1000000), "孔宽", 0);
  close(number(child(hole, "size"), 2), std::round(size.y * 1000000), "孔高", 0);
  close(number(child(hole, "plating")), plated ? 0 : 1, "金属化", 0);
}
void reference_sizes_and_plating_are_preserved() {
  for (const bool plated : {false, true}) {
    for (const auto size : {Point2D{0.4, 0.6}, Point2D{0.4, 0.4}}) {
      auto source = records(size);
      source.pad_stacks.front().drill->plated = plated;
      check_hole(exported(project(source)), 3, size, plated);
    }
    for (const auto size : {Point2D{2.4384, 0.762}, Point2D{0.762, 2.9464}, Point2D{0.6604, 2.4384}}) {
      auto source = records(size, true);
      source.pad_stacks.front().drill->plated = plated;
      check_hole(exported(project(source)), 1, size, plated);
    }
  }
  check_hole(exported(project(records({0.6, 0.6}, true))), 0, {0.6, 0.6});
  auto circular = records({0.4, 0.6});
  circular.rectangles.pop_back();
  circular.circles.push_back({"hole", {}, 0.3});
  check_hole(exported(project(circular)), 0, {0.6, 0.6});
}
void orthogonal_holes_exchange_axes_once() {
  for (const bool oval : {false, true}) {
    for (const double angle : {0.0, pi / 2, -pi / 2, 3 * pi / 2, pi}) {
      const auto source = records({0.4, 0.6}, oval, angle);
      const bool swap = std::abs(std::sin(angle)) > 0.5;
      check_hole(exported(project(source)), oval ? 1 : 3,
                 swap ? Point2D{0.6, 0.4} : Point2D{0.4, 0.6});
    }
  }
}
void offset_and_shared_rotation_apply_instance_rotation_once() {
  auto source = records({0.4, 0.6});
  source.rectangles.front() = rectangle("copper", {4, 3}, {}, pi / 6);
  source.rectangles.back() = rectangle("hole", {0.4, 0.6}, {1, -0.3}, pi / 6 + pi / 2);
  source.pad_stacks.front().drill->positions = {{0.2, 0.1}};
  source.pads.front().rotation = pi / 4;
  const auto target = exported(project(source));
  check_hole(target, 3, {0.6, 0.4});
  const auto& at = child(child(target, "pad"), "at");
  close(number(at), 3 + 1.4 / std::sqrt(2.0), "偏心孔全局X");
  close(number(at, 2), -4 - 1 / std::sqrt(2.0), "偏心孔全局Y");
  close(number(at, 3), 75, "共同角与放置角");
  const auto& copper = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "rectangle");
  const double x = number(child(copper, "offsetX")) / 1000000;
  const double y = -number(child(copper, "offsetY")) / 1000000;
  close(std::cos(pi / 6) * x - std::sin(pi / 6) * y, -1.2, "铜与孔相对偏移X", 0.000001);
  close(std::sin(pi / 6) * x + std::cos(pi / 6) * y, 0.2, "铜与孔相对偏移Y", 0.000001);
}
void round_copper_does_not_constrain_hole_angle() {
  auto source = records({0.4, 0.6}, false, 0.2);
  source.rectangles.erase(source.rectangles.begin());
  source.circles.push_back({"copper", {}, 2});
  source.pads.front().rotation = 0.3;
  const auto target = exported(project(source));
  check_hole(target, 3, {0.4, 0.6});
  close(number(child(child(target, "pad"), "at"), 3), 0.5 * 180 / pi,
        "圆铜层须允许由非圆孔决定共同角");
}
void fallback_pad_keeps_hole_shape_and_rotation() {
  FootprintIR footprint{};
  footprint.name = "fallback";
  FootprintPadIR pad{};
  pad.id = "p"; pad.number = "1"; pad.type = "np_thru_hole"; pad.at = {3, 4, 45};
  pad.size = {4, 3}; pad.shape = "rect"; pad.drill_size = Point2D{0.4, 0.6}; pad.layers = {"F.Cu"};
  pad.drill_shape = FootprintDrillShape::Rectangle; pad.drill_rotation = pi / 2;
  footprint.pads.push_back(std::move(pad));
  check_hole(exported({{footprint}}), 3, {0.6, 0.4}, false);
}
void hole_rotation_quantization_keeps_the_total_error_budget() {
  auto source = records({1000000, 0.6}, false, 0.1234567);
  source.rectangles.erase(source.rectangles.begin());
  source.circles.push_back({"copper", {}, 1000000});
  const auto package = project(source);
  const auto output = export_gftp(package);
  require(!output.ok && std::any_of(output.diagnostics.begin(), output.diagnostics.end(), [](const auto& d) {
    return d.code == "TARGET_PRECISION_LIMIT";
  }), "非圆孔的角量化误差必须计入0.001mm总轮廓预算");
}
void noncoaxial_regular_copper_preserves_the_hole_frame() {
  const auto target = exported(project(records({0.4, 0.6}, false, pi / 6)));
  check_hole(target, 3, {0.4, 0.6});
  const auto& at = child(child(target, "pad"), "at");
  close(number(at, 3), 30, "非共轴栈须保留真实孔角度");
  const auto angle = number(at, 3) * pi / 180;
  const auto& copper = child(child(child(child(target, "gpadstack"), "design_layer"), "regularpad"), "custom");
  std::size_t edges = 0;
  for (const auto& item : copper.items) {
    if (!item.is_list() || item.items.front().value != "gr_line") continue;
    const auto& start = child(item, "start");
    const auto x = number(start) / 1000000, y = -number(start, 2) / 1000000;
    const Point2D global{number(at) + std::cos(angle) * x - std::sin(angle) * y,
                         -number(at, 2) + std::sin(angle) * x + std::cos(angle) * y};
    const bool corner = (std::abs(global.x - 1) < 0.001 || std::abs(global.x - 5) < 0.001) &&
                        (std::abs(global.y - 2.5) < 0.001 || std::abs(global.y - 5.5) < 0.001);
    require(corner, "铜轮廓必须保留源全局角点，不能跟随孔旋转");
    ++edges;
  }
  require(edges == 4, "矩形铜面必须保留四条边");
}
void unsupported_hole_geometry_stays_blocked() {
  auto blocked = [](const DisaFootprintRecordSet& source, const std::string& label) {
    std::vector<FootprintDiagnostic> diagnostics;
    const auto package = footprint_package_from_disa_records(source, diagnostics);
    require(std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) {
      return d.severity == "blocking";
    }) || !export_gftp(package).ok, label);
  };
  auto source = records({0.4, 0.6});
  source.rectangles.back().chamfer_x = source.rectangles.back().chamfer_y = 0.1;
  source.rectangles.back().corners.fill(DisaRectangleCorner::Elliptic);
  blocked(source, "一般圆角孔不能冒充直角矩形孔或长圆槽");
  source.rectangles.back().corners.fill(DisaRectangleCorner::LineSegment);
  blocked(source, "切角孔不能丢角后输出矩形孔");
  source = records({0.4, 0.6});
  source.pad_stacks.front().drill->positions.push_back({1, 0});
  blocked(source, "多孔阵列仍须明确拒绝");
  source.pad_stacks.front().drill->positions = {{0, 0}};
  source.pad_stacks.front().drill->hole_shape = "unconfirmed";
  blocked(source, "未知孔形不能按外接框导出");
}
}  // namespace

int main() {
  try {
    reference_sizes_and_plating_are_preserved();
    orthogonal_holes_exchange_axes_once();
    offset_and_shared_rotation_apply_instance_rotation_once();
    round_copper_does_not_constrain_hole_angle();
    fallback_pad_keeps_hole_shape_and_rotation();
    hole_rotation_quantization_keeps_the_total_error_budget();
    noncoaxial_regular_copper_preserves_the_hole_frame();
    unsupported_hole_geometry_stays_blocked();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
