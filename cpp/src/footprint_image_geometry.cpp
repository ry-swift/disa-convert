#include "footprint_image_geometry.hpp"
#include "footprint_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_rectangle_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace disa_converter::detail {
DisaFootprintImageRecord read_footprint_image_record(const DisaXmlDocument& document,
    std::size_t node, std::string id, std::optional<std::string> uuid) {
  DisaFootprintImageRecord image{.id = std::move(id), .uuid = std::move(uuid),
      .layer = disa_xml_text(document, node, "Layer").value_or(""),
      .board = disa_xml_text(document, node, "Board").value_or(""),
      .keep_ratio = disa_xml_bool(document, node, "KeepRatio"),
      .mirrored = disa_xml_bool(document, node, "Mirror")};
  for (const auto child : disa_xml_children(document, node, "Source")) {
    std::string source;
    for (const auto text : document.nodes[child].children)
      if (document.nodes[text].type == DisaXmlNodeType::Text || document.nodes[text].type == DisaXmlNodeType::CData)
        source += document.nodes[text].text;
    image.sources.push_back(std::move(source));
  }
  return image;
}

std::vector<FootprintKeepoutIR> project_footprint_image(const DisaFootprintImageRecord& image,
    const DisaFootprintRecordSet& records, const DisaSymbolMaps& maps,
    const std::string& footprint_name, std::vector<FootprintDiagnostic>& diagnostics,
    std::size_t max_segments, std::size_t& projected_identity_bytes) {
  const auto path = "$.FootprintImage." + image.id;
  const auto reject = [&](std::string code, std::string message) {
    diagnostics.push_back({"blocking", std::move(code), std::move(message), path});
    return std::vector<FootprintKeepoutIR>{};
  };
  if (image.sources.empty()) return reject("INVALID_DISA_CARDINALITY", "封装图片必须声明Source");
  if (image.sources.size() != 1 || !image.keep_ratio || !image.mirrored ||
      *image.keep_ratio || *image.mirrored)
    return reject("TARGET_SEMANTICS_UNCONFIRMED", "封装图片仅支持已取证的单面、非镜像且不保持比例的静态几何");
  const auto board = maps.rectangles.find(image.board);
  if (board == maps.rectangles.end()) return reject("MISSING_OBJECT_REFERENCE", "封装图片Board矩形不存在");
  const auto& rectangle = *board->second;
  if (!std::isfinite(rectangle.width) || !std::isfinite(rectangle.height) ||
      !std::isfinite(rectangle.position.x) || !std::isfinite(rectangle.position.y) ||
      !std::isfinite(rectangle.rotation) || rectangle.width <= 0 || rectangle.height <= 0)
    return reject("INVALID_DISA_GEOMETRY", "封装图片Board必须具有有限正尺寸");
  try { validate_rectangle_chamfer(rectangle); }
  catch (const std::exception& error) { return reject("INVALID_DISA_GEOMETRY", error.what()); }
  if (rectangle.rotation != 0 || rectangle_has_chamfer(rectangle))
    return reject("TARGET_SEMANTICS_UNCONFIRMED", "封装图片旋转或倒角Board的变换语义尚未取证");
  if (std::none_of(records.polygons.begin(), records.polygons.end(),
      [&](const auto& polygon) { return polygon.id == image.sources.front(); }))
    return reject("UNSUPPORTED_DISA_OBJECT_TYPE", "封装图片Source仅支持已取证的Polygon2D");

  // 已取证Source为全局坐标且与Board等框；再次按Board拟合会移动已有图片几何。
  auto projected_bytes = projected_identity_bytes;
  const auto first_diagnostic = diagnostics.size();
  auto pieces = project_footprint_regions({.id = image.id, .uuid = image.uuid, .layer = image.layer,
      .region_type = "Fill", .shape = image.sources.front()}, records, maps, footprint_name,
      diagnostics, max_segments, projected_bytes);
  for (auto index = first_diagnostic; index < diagnostics.size(); ++index)
    diagnostics[index].path = path;
  if (pieces.empty()) return {};
  Point2D low{std::numeric_limits<double>::infinity(), std::numeric_limits<double>::infinity()};
  Point2D high{-low.x, -low.y};
  const auto include = [&](Point2D point) {
    low.x = std::min(low.x, point.x); low.y = std::min(low.y, point.y);
    high.x = std::max(high.x, point.x); high.y = std::max(high.y, point.y);
  };
  for (auto& piece : pieces) {
    piece.source_type = "FootprintImage";
    if (piece.shape == "Circle") {
      include({piece.center.x - piece.radius, piece.center.y - piece.radius});
      include({piece.center.x + piece.radius, piece.center.y + piece.radius});
    } else for (const auto point : piece.outline) include(point);
  }
  const auto& position = rectangle.position;
  const double mismatch = std::max({std::abs(low.x - position.x),
      std::abs(low.y - (position.y - rectangle.height)),
      std::abs(high.x - (position.x + rectangle.width)), std::abs(high.y - position.y)});
  if (!std::isfinite(mismatch) || mismatch > kGeometryTolerance - 1e-8)
    return reject("TARGET_SEMANTICS_UNCONFIRMED", "封装图片Source与Board不等框，不能猜测缩放或位移规则");
  projected_identity_bytes = projected_bytes;
  return pieces;
}
}  // namespace disa_converter::detail
