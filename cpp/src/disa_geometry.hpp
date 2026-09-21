#pragma once
#include "disa_converter/symbol.hpp"
#include <array>
#include <span>
#include <stdexcept>

namespace disa_converter::detail {
inline constexpr double kGeometryTolerance = 0.001;
inline constexpr std::size_t kGeometryMaxSegments = 4096;
Point2D rotate_translate(Point2D local, Point2D origin, double radians);
std::array<Point2D, 4> rectangle_corners(Point2D origin, double width, double height, double radians);
Point2D circle_point(Point2D center, double radius, double angle);
std::vector<Point2D> sample_arc(Point2D center, double radius, double begin, double end);
std::vector<Point2D> sample_bezier(std::span<const Point2D> controls);
void append_connected(std::vector<Point2D>& result, std::span<const Point2D> segment);
}  // namespace disa_converter::detail
