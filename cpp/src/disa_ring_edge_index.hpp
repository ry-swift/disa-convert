#pragma once

#include "disa_geometry.hpp"

#include <algorithm>

namespace disa_converter::detail {
class DisaRingEdgeIndex {
 public:
  DisaRingEdgeIndex(std::span<const Point2D> ring, std::size_t& work) : ring_(ring), work_(work) {
    if (ring.size() < 2) throw std::runtime_error("环边索引缺少有效边");
    const auto count = ring.size() - 1;
    consume(count);
    order_.reserve(count);
    boxes_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
      order_.push_back(i);
      boxes_.push_back(box(ring[i], ring[i + 1]));
    }
    build(0, count);
  }

  template <typename Visitor>
  void overlapping(Point2D a, Point2D b, Visitor visitor) const {
    visit(0, box(a, b), visitor);
  }

 private:
  struct Box { double low_x, low_y, high_x, high_y; };
  struct Node { Box bounds; std::size_t begin, end, left = 0, right = 0; };
  std::span<const Point2D> ring_;
  std::size_t& work_;
  std::vector<std::size_t> order_;
  std::vector<Box> boxes_;
  std::vector<Node> nodes_;

  void consume(std::size_t amount = 1) const {
    if (amount > work_) throw GeometryResourceLimit("环边空间索引超过共享8M工作预算");
    work_ -= amount;
  }
  static Box box(Point2D a, Point2D b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x), std::max(a.y, b.y)};
  }
  static bool overlaps(const Box& a, const Box& b) {
    return !(a.high_x < b.low_x || b.high_x < a.low_x || a.high_y < b.low_y || b.high_y < a.low_y);
  }
  std::size_t build(std::size_t begin, std::size_t end) {
    consume();
    auto bounds = boxes_[order_[begin]];
    for (auto i = begin + 1; i < end; ++i) {
      consume();
      const auto& next = boxes_[order_[i]];
      bounds = {std::min(bounds.low_x, next.low_x), std::min(bounds.low_y, next.low_y),
                std::max(bounds.high_x, next.high_x), std::max(bounds.high_y, next.high_y)};
    }
    const auto index = nodes_.size();
    nodes_.push_back({bounds, begin, end});
    if (end - begin <= 8) return index;
    const bool y = bounds.high_y - bounds.low_y > bounds.high_x - bounds.low_x;
    const auto middle = begin + (end - begin) / 2;
    std::nth_element(order_.begin() + begin, order_.begin() + middle, order_.begin() + end,
        [&](std::size_t a, std::size_t b) {
          consume();
          const auto& first = boxes_[a];
          const auto& second = boxes_[b];
          const auto x = y ? first.low_y / 2 + first.high_y / 2 : first.low_x / 2 + first.high_x / 2;
          const auto z = y ? second.low_y / 2 + second.high_y / 2 : second.low_x / 2 + second.high_x / 2;
          return x != z ? x < z : a < b;
        });
    const auto left = build(begin, middle), right = build(middle, end);
    nodes_[index].left = left;
    nodes_[index].right = right;
    return index;
  }
  template <typename Visitor>
  void visit(std::size_t index, const Box& query, Visitor& visitor) const {
    consume();
    const auto& node = nodes_[index];
    // 只排除严格分离的包围盒，接触、共线和最终相交判断仍交给原几何谓词。
    if (!overlaps(node.bounds, query)) return;
    if (node.left || node.right) {
      visit(node.left, query, visitor);
      visit(node.right, query, visitor);
      return;
    }
    for (auto i = node.begin; i < node.end; ++i) {
      consume();
      const auto edge = order_[i];
      if (overlaps(boxes_[edge], query)) visitor(ring_[edge], ring_[edge + 1]);
    }
  }
};
}  // namespace disa_converter::detail
