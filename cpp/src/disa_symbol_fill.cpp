#include "disa_symbol_fill.hpp"
#include "disa_face_geometry.hpp"
#include "disa_font_boolean.hpp"
#include "disa_geometry.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace disa_converter::detail {
bool patterned_fill(const DisaSymbolShapeRecord& source) {
  return source.fill_style && *source.fill_style != "None" && *source.fill_style != "Solid";
}

TextGlyphs project_symbol_fill(const DisaSymbolShapeRecord& source, const DisaSymbolMaps& maps,
                              std::size_t max_segments) {
  if (!patterned_fill(source) || source.fill_visible == false ||
      (source.fill_color.size() == 4 && source.fill_color[3] == 0)) return {};
  const auto width = source.fill_line_width.value_or(source.line_width.value_or(0.254));
  if (!std::isfinite(width) || width <= 0) throw GeometryUnsupported("样式填充需要正有限FillLineWidth");
  validate_target_circle(width / 2);
  std::size_t work = kGeometryMaxWork;
  DisaFootprintRecordSet records;
  records.polygons.push_back({.id = "fill", .outline = source.shape});
  std::vector<DisaFaceGeometry> faces;
  try {
    faces.push_back(sample_disa_face("fill", records, maps, max_segments, work));
    validate_disa_face(faces.front(), work);
  } catch (const GeometryResourceLimit&) { throw; }
  catch (const GeometryPrecisionLimit&) { throw; }
  catch (const std::runtime_error& error) {
    throw GeometryUnsupported(std::string("样式填充需要可证实的简单面覆盖: ") + error.what());
  }
  const auto& style = *source.fill_style;
  constexpr double diagonal = 0.7071067811865475244;
  std::vector<Point2D> normals;
  if (style == "TransverseLine" || style == "Grid") normals.push_back({0, 1});
  if (style == "VerticalLine" || style == "Grid") normals.push_back({1, 0});
  if (style == "LeftSlash" || style == "DiagonalGrid") normals.push_back({diagonal, diagonal});
  if (style == "RightSlash" || style == "DiagonalGrid") normals.push_back({diagonal, -diagonal});
  if (normals.empty()) throw GeometryUnsupported("未知填充样式");
  // 4001.22 §4.2.4 允许工具决定网格间距；固定世界原点，相邻中心线间距至少四倍线宽。
  const double pitch = std::max(1.0, 4 * width);
  if (!std::isfinite(pitch)) throw GeometryPrecisionLimit("填充间距超出有限范围");
  for (const auto normal : normals) {
    const Point2D tangent{-normal.y, normal.x};
    double low = std::numeric_limits<double>::infinity(), high = -low, begin = low, end = high;
    for (const auto point : faces.front().outline) {
      const auto n = point.x * normal.x + point.y * normal.y;
      const auto t = point.x * tangent.x + point.y * tangent.y;
      low = std::min(low, n); high = std::max(high, n); begin = std::min(begin, t); end = std::max(end, t);
    }
    const auto first = std::ceil((low - width / 2) / pitch);
    const auto last = std::floor((high + width / 2) / pitch);
    if (!std::isfinite(first) || !std::isfinite(last) || last - first > static_cast<double>(max_segments))
      throw GeometryResourceLimit("填充线数量超过分段预算");
    for (std::size_t i = 0; static_cast<double>(i) <= last - first; ++i) {
      if (work == 0 || faces.size() > max_segments) throw GeometryResourceLimit("填充条带超过共享预算");
      --work;
      const auto center = (first + static_cast<double>(i)) * pitch;
      if (center + width / 2 <= low || center - width / 2 >= high) continue;
      const auto at = [&](double n, double t) { return Point2D{normal.x * n + tangent.x * t, normal.y * n + tangent.y * t}; };
      const auto a = at(center - width / 2, begin - pitch), b = at(center + width / 2, begin - pitch),
                 c = at(center + width / 2, end + pitch), d = at(center - width / 2, end + pitch);
      faces.push_back({.outline = {a, b, c, d, a}});
    }
  }
  auto polygons = faces.size() == 1 ? std::vector<std::vector<Point2D>>{} :
      font_face_boolean(faces, std::nullopt, max_segments, work, 1);
  return std::make_shared<const std::vector<std::vector<Point2D>>>(std::move(polygons));
}
}
