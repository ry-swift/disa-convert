#pragma once
#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include <array>
#include "disa_converter/array_view.hpp"
#include <stdexcept>

namespace disa_converter::detail {
inline constexpr double kGeometryTolerance = 0.001;
inline constexpr std::size_t kGeometryMaxSegments = kDefaultCurveSegments;
inline constexpr std::size_t kGeometryMaxWork = 8U * 1024U * 1024U;
class GeometryResourceLimit : public std::length_error {
 public:
  using std::length_error::length_error;
};
class GeometryPrecisionLimit : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};
class GeometryUnsupported : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};
struct ArcAngles {
  double start;
  double sweep;
  bool full_circle = false;
};
ArcAngles normalize_arc_angles(double begin, double end, double max_radius, Point2D center = {});
void validate_geometry_segments(std::size_t max_segments);
void validate_target_polyline(ArrayView<Point2D> points);
void validate_target_circle(double radius);
void validate_simple_polygon(ArrayView<Point2D> points, std::size_t* shared_work = nullptr);
bool snap_computed_ring_endpoints(std::vector<Point2D>& points, double scale, bool computed_start = false);
double computed_endpoint_error_bound(double scale);
bool within_computed_endpoint_error(Point2D point, Point2D anchor, double scale);
Point2D rotate_translate(Point2D local, Point2D origin, double radians);
std::array<Point2D, 4> rectangle_corners(Point2D origin, double width, double height, double radians);
Point2D circle_point(Point2D center, double radius, double angle);
std::vector<Point2D> sample_arc(Point2D center, double radius, double begin, double end,
                              std::size_t max_segments = kGeometryMaxSegments,
                              double chord_error = 0.0009);
std::vector<Point2D> sample_bezier(ArrayView<Point2D> controls,
                                 std::size_t max_segments = kGeometryMaxSegments,
                                 std::size_t* remaining_work = nullptr,
                                 double chord_error = 0.0009);
void append_connected(std::vector<Point2D>& result, ArrayView<Point2D> segment,
                      std::size_t max_segments = kGeometryMaxSegments, bool source_zero_line = false,
                      std::optional<double> previous_computed_scale = std::nullopt,
                      std::optional<double> next_computed_scale = std::nullopt,
                      std::optional<Point2D> previous_anchor = std::nullopt,
                      std::optional<Point2D> next_anchor = std::nullopt);
}  // namespace disa_converter::detail
