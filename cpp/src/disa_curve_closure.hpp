#pragma once

#include "disa_symbol_geometry.hpp"
#include "disa_converter/array_view.hpp"

namespace disa_converter::detail {
enum class CurveClosurePolicy { PreserveSource, RequireClosed, AutoCloseFace };
struct CurveClosureResult {
  bool normalized = false;
  double gap = 0;
  double displacement = 0;
  double bound = 0;
};

bool footprint_layer_requires_closed(std::string_view layer);
void append_curve_segment(std::vector<Point2D>& points, ArrayView<Point2D> segment,
    std::size_t max_segments, bool source_noop, CurveEndpoint previous, CurveEndpoint next,
    bool* closed_seams_normalized = nullptr);
std::optional<Point2D> curve_source_anchor(const std::string& reference, const DisaSymbolMaps& maps,
    bool first, std::size_t& remaining_work, std::size_t depth = 0);
CurveClosureResult normalize_curve_closure(std::vector<Point2D>& points, const std::string& reference,
    const DisaSymbolMaps& maps, std::size_t& remaining_work,
    CurveClosurePolicy policy = CurveClosurePolicy::PreserveSource,
    std::size_t depth = 0);
}  // namespace disa_converter::detail
