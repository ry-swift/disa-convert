#include "../src/disa_face_geometry.hpp"
#include "../src/disa_geometry.hpp"
#include "../src/disa_ring_edge_index.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;

void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}

template <typename Exception, typename Function>
void rejected(Function operation, const char* message) {
  try { operation(); }
  catch (const Exception&) { return; }
  throw std::runtime_error(message);
}

std::vector<Point2D> circle_polygon(std::size_t count, double radius) {
  std::vector<Point2D> points;
  for (std::size_t i = 0; i < count; ++i) {
    const auto angle = 2 * std::acos(-1.0) * static_cast<double>(i) / static_cast<double>(count);
    points.push_back({radius * std::cos(angle), radius * std::sin(angle)});
  }
  points.push_back(points.front());
  return points;
}

std::vector<Point2D> rectangle(double x, double y, double width, double height) {
  return {{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}, {x, y}};
}

long double area(const std::vector<Point2D>& ring) {
  long double sum = 0;
  for (std::size_t i = 1; i < ring.size(); ++i)
    sum += static_cast<long double>(ring[i - 1].x) * ring[i].y -
        static_cast<long double>(ring[i - 1].y) * ring[i].x;
  return std::abs(sum) / 2;
}

void separated_edges_do_not_pay_a_quadratic_estimate() {
  const auto ring = circle_polygon(6000, 100);
  auto work = kGeometryMaxWork;
  validate_simple_polygon(ring, &work);
  require(work > kGeometryMaxWork / 2, "空间分离的边应按排序和实际候选计费，不能预扣N平方");
  auto grid_ring = ring;
  for (auto& p : grid_ring) p = {quantize_s_expr_decimal(p.x), quantize_s_expr_decimal(p.y)};
  auto grid_work = kGeometryMaxWork;
  validate_simple_polygon(grid_ring, &grid_work);
  require(kGeometryMaxWork - work > (kGeometryMaxWork - grid_work) * 3 / 2,
      "已在目标网格的相同坐标应复用已完成的拓扑证明，不重复扣除完整检查工作");
}

void many_holes_decompose_within_the_shared_budget() {
  DisaFaceGeometry face{.outline = circle_polygon(6000, 100)};
  for (int y = -3; y < 3; ++y)
    for (int x = -3; x < 3; ++x) face.holes.push_back(rectangle(x * 10.0, y * 10.0, 2, 2));
  auto work = kGeometryMaxWork;
  validate_disa_face(face, work);
  const auto pieces = decompose_disa_face(face, 65536, work);
  require(!pieces.empty() && work > 0, "大轮廓与分离内洞应在同一8M预算内完成验证和分解");
  long double expected = area(face.outline), actual = 0;
  for (const auto& hole : face.holes) expected -= area(hole);
  for (const auto& piece : pieces) actual += area(piece);
  require(std::abs(expected - actual) < 0.001L, "活动边扫描不得丢失内洞或分片覆盖面积");
  auto repeated_work = kGeometryMaxWork;
  validate_disa_face(face, repeated_work);
  const auto repeated = decompose_disa_face(face, 65536, repeated_work);
  require(pieces.size() == repeated.size(), "相同面输入的分片数量必须确定");
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    require(pieces[i].size() == repeated[i].size(), "相同面输入的分片顶点数必须确定");
    for (std::size_t j = 0; j < pieces[i].size(); ++j)
      require(pieces[i][j].x == repeated[i][j].x && pieces[i][j].y == repeated[i][j].y,
          "活动边顺序不得改变确定性输出");
  }
}

void nested_long_rings_use_local_edge_candidates() {
  DisaFaceGeometry face{.outline = circle_polygon(6000, 100), .holes = {circle_polygon(4000, 90)}};
  auto work = kGeometryMaxWork;
  validate_disa_face(face, work);
  require(work > kGeometryMaxWork / 2,
      "内外长环整体包围盒重叠时，仍应只对局部可能接触的边执行精确检查");
}

void ring_edge_index_keeps_every_touching_candidate() {
  std::vector<Point2D> ring;
  for (int i = 0; i < 32; ++i) {
    ring.push_back({static_cast<double>(i % 8), static_cast<double>(i / 8)});
    ring.push_back({static_cast<double>(i % 8), static_cast<double>(i / 8 + 1)});
  }
  ring.push_back(ring.front());
  auto work = kGeometryMaxWork;
  DisaRingEdgeIndex index(ring, work);
  for (const auto& query : {rectangle(2, 1, 1, 1), rectangle(0, 0, 7, 4), rectangle(-2, -2, 1, 1)}) {
    for (std::size_t i = 1; i < query.size(); ++i) {
      const auto a = query[i - 1], b = query[i];
      std::vector<std::array<double, 4>> expected, actual;
      for (std::size_t j = 1; j < ring.size(); ++j) {
        const auto c = ring[j - 1], d = ring[j];
        if (!(std::max(a.x, b.x) < std::min(c.x, d.x) || std::max(c.x, d.x) < std::min(a.x, b.x) ||
              std::max(a.y, b.y) < std::min(c.y, d.y) || std::max(c.y, d.y) < std::min(a.y, b.y)))
          expected.push_back({c.x, c.y, d.x, d.y});
      }
      index.overlapping(a, b, [&](Point2D c, Point2D d) { actual.push_back({c.x, c.y, d.x, d.y}); });
      std::sort(expected.begin(), expected.end());
      std::sort(actual.begin(), actual.end());
      require(expected == actual, "环边索引不得漏掉端点接触、共线或重复候选");
    }
  }
  auto tiny_work = std::size_t{3};
  rejected<GeometryResourceLimit>([&] { DisaRingEdgeIndex limited(ring, tiny_work); },
      "索引构造必须受调用方实际剩余预算约束");
}

void touching_and_quantized_contacts_stay_blocked() {
  DisaFaceGeometry face{.outline = rectangle(0, 0, 4, 4), .holes = {rectangle(3, 1, 1, 1)}};
  auto work = kGeometryMaxWork;
  rejected<std::runtime_error>([&] { validate_disa_face(face, work); },
      "包围盒相接不能被当成严格分离而放过真实接触");
  face.holes.front() = rectangle(3, 1, 0.9999996, 1);
  work = kGeometryMaxWork;
  rejected<GeometryPrecisionLimit>([&] { validate_disa_face(face, work); },
      "量化把源内外环间隙变为接触时仍须精度拒绝");
  face.holes = {rectangle(1, 1, 1, 1), rectangle(2, 1, 0.5, 0.5)};
  work = kGeometryMaxWork;
  rejected<std::runtime_error>([&] { validate_disa_face(face, work); }, "内洞包围盒接触仍须检查真实边界");
  face.holes.back() = rectangle(2.0000004, 1, 0.5, 0.5);
  work = kGeometryMaxWork;
  rejected<GeometryPrecisionLimit>([&] { validate_disa_face(face, work); },
      "源内洞严格分离也不能跳过量化后的再次关系验证");
  const std::vector<Point2D> crossed{{0, 0}, {4, 4}, {0, 4}, {4, 0}, {0, 0}};
  rejected<std::runtime_error>([&] { validate_simple_polygon(crossed); }, "宽阶段后仍须拒绝真实自交");
}

void dense_candidates_and_tiny_budgets_stay_bounded() {
  std::vector<Point2D> ring;
  constexpr int side_points = 5000;
  for (int i = 0; i <= side_points; ++i) ring.push_back({0, i * 0.01});
  for (int i = side_points; i >= 0; --i) ring.push_back({1, i * 0.01});
  ring.push_back(ring.front());
  validate_simple_polygon(ring);
  ring.clear();
  constexpr std::size_t star_points = 250000;
  for (std::size_t i = 0; i < star_points; ++i) {
    const auto angle = 2 * std::acos(-1.0) * static_cast<double>((i * 124999) % star_points) / star_points;
    ring.push_back({std::cos(angle), std::sin(angle)});
  }
  ring.push_back(ring.front());
  // 两个主轴都密集的星形候选仍受真实8M预算约束，不能借轴选择取消资源边界。
  rejected<GeometryResourceLimit>([&] { validate_simple_polygon(ring); },
      "密集候选的实际工作超过8M时必须明确拒绝");
  auto work = std::size_t{3};
  rejected<GeometryResourceLimit>([&] { validate_simple_polygon(rectangle(0, 0, 1, 1), &work); },
      "调用方的剩余共享预算不能被内部重置");
}
}  // namespace

int main() {
  try {
    separated_edges_do_not_pay_a_quadratic_estimate();
    many_holes_decompose_within_the_shared_budget();
    nested_long_rings_use_local_edge_candidates();
    ring_edge_index_keeps_every_touching_candidate();
    touching_and_quantized_contacts_stay_blocked();
    dense_candidates_and_tiny_budgets_stay_bounded();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
