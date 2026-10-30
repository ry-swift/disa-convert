#include "disa_font_geometry.hpp"
#include "disa_face_geometry.hpp"
#include "disa_geometry.hpp"
#include "disa_rectangle_geometry.hpp"
#include "disa_standard.hpp"
#include "disa_compatibility.hpp"
#include "disa_font_boolean.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <set>

namespace disa_converter::detail {
namespace {
std::vector<std::string> values(const DisaXmlDocument& doc, std::size_t node, std::string_view name) {
  std::vector<std::string> result;
  for (const auto child : disa_xml_children(doc, node, name)) {
    std::string value;
    for (const auto i : doc.nodes[child].children)
      if (doc.nodes[i].type == DisaXmlNodeType::Text || doc.nodes[i].type == DisaXmlNodeType::CData)
        value += doc.nodes[i].text;
    result.push_back(std::move(value));
  }
  return result;
}
void consume(std::size_t& work) {
  if (work == 0) throw GeometryResourceLimit("内嵌字形超过共享8M工作预算");
  --work;
}
// 在字号缩放后采样，避免单位字形的采样误差被大字号放大。
void read_geometry(const DisaXmlDocument& doc, std::size_t node, double scale, DisaFootprintRecordSet& r) {
  const auto id = disa_xml_text(doc, node, "ID").value_or("");
  const auto number = [&](std::string_view key) { return disa_xml_number(doc, node, key).value_or(0); };
  const auto point = [&](std::string_view key, double factor) {
    const auto children = disa_xml_children(doc, node, key);
    if (children.empty()) return Point2D{};
    return Point2D{disa_xml_number(doc, children.front(), "X").value_or(0) * factor,
                   disa_xml_number(doc, children.front(), "Y").value_or(0) * factor};
  };
  const auto text = [&](std::string_view key) { return disa_xml_text(doc, node, key).value_or(""); };
  const auto& type = doc.nodes[node].name;
  if (type == "Rectangle") r.rectangles.push_back({.id = id, .position = point("Position", scale),
      .width = number("Width") * scale, .height = number("Height") * scale, .rotation = number("Rotation"),
      .chamfer_x = compatible_rectangle_chamfer(doc, node, "ChamferX") * scale,
      .chamfer_y = compatible_rectangle_chamfer(doc, node, "ChamferY") * scale,
      .corners = read_rectangle_corners(doc, node)});
  else if (type == "Circle2D") r.circles.push_back({id, point("CenterPoint", scale), number("Radius") * scale});
  else if (type == "LineSegment2D") r.line_segments.push_back({id, point("StartPoint", scale), point("EndPoint", scale)});
  else if (type == "Arc2D") r.arcs.push_back({id, point("CenterPoint", scale), number("Radius") * scale,
      number("StartAngle"), number("EndAngle")});
  else if (type == "Polycurve2D") r.polycurves.push_back({id, values(doc, node, "Curve")});
  else if (type == "Polygon2D") r.polygons.push_back({id, text("Outline"), values(doc, node, "Hole")});
  else if (type == "Donut") r.donuts.push_back({id, point("CenterPoint", scale),
      number("InnerRadius") * scale, number("OuterRadius") * scale});
  else if (type == "Stroke") r.strokes.push_back({id, text("Curve"), number("Width") * scale});
  else if (type == "NGON") r.ngons.push_back({id, point("CenterPoint", scale), number("Radius") * scale,
      number("Sides"), number("Rotation"), disa_xml_bool(doc, node, "IsCircumscribed").value_or(true)});
  else if (type == "Ellipse2D" || type == "EllipticArc2D") {
    const auto axis = disa_xml_children(doc, node, "AxisX").empty() ? Point2D{1, 0} : point("AxisX", 1);
    if (type == "Ellipse2D") r.ellipses.push_back({id, point("CenterPoint", scale),
        number("RadiusX") * scale, number("RadiusY") * scale, axis});
    else r.elliptic_arcs.push_back({id, point("CenterPoint", scale), number("RadiusX") * scale,
        number("RadiusY") * scale, axis, number("StartAngle"), number("EndAngle")});
  } else if (type == "BezierCurve2D") {
    DisaSymbolBezierRecord curve{.id = id};
    for (const auto child : disa_xml_children(doc, node, "ControlPoint"))
      curve.points.push_back({disa_xml_number(doc, child, "X").value_or(0) * scale,
                              disa_xml_number(doc, child, "Y").value_or(0) * scale});
    r.beziers.push_back(std::move(curve));
  } else throw std::runtime_error("内嵌字形引用了非几何对象: " + type);
}
template<class T> auto index(const std::vector<T>& records) {
  std::unordered_map<std::string, const T*> result;
  for (const auto& record : records) result.emplace(record.id, &record);
  return result;
}
}

DisaEmbeddedFonts::DisaEmbeddedFonts(const DisaXmlDocument& doc) : doc_(doc) {
  if (!doc.root_index) return;
  for (const auto node : doc.nodes[*doc.root_index].children) {
    if (const auto id = disa_xml_text(doc, node, "ID")) ids_.emplace(*id, node);
    if (doc.nodes[node].name == "Text2D")
      texts_by_font_[disa_xml_text(doc, node, "FontDefinition").value_or("")].push_back(node);
    if (doc.nodes[node].name == "FontSubsetting")
      subsets_[{disa_xml_text(doc, node, "FontDefinition").value_or(""),
                disa_xml_text(doc, node, "Text").value_or("")}].push_back(node);
  }
}
const std::vector<std::size_t>* DisaEmbeddedFonts::find(std::size_t text) const {
  const auto found = subsets_.find({disa_xml_text(doc_, text, "FontDefinition").value_or(""),
                                    disa_xml_text(doc_, text, "Text").value_or("")});
  return found == subsets_.end() ? nullptr : &found->second;
}
bool DisaEmbeddedFonts::matches(std::size_t text) const { return find(text) != nullptr; }
bool DisaEmbeddedFonts::covers_font(std::size_t font, const std::unordered_set<std::string>& active_texts) const {
  const auto id = disa_xml_text(doc_, font, "ID");
  bool found = false;
  const auto consumers = texts_by_font_.find(id.value_or(""));
  if (consumers == texts_by_font_.end()) return false;
  for (const auto node : consumers->second) {
    if (!active_texts.contains(disa_xml_text(doc_, node, "ID").value_or(""))) continue;
    if (!matches(node)) return false;
    found = true;
  }
  return found;
}

EmbeddedText DisaEmbeddedFonts::project(std::size_t text, std::size_t max_segments, std::size_t& work) const {
  const auto* matches = find(text);
  if (!matches || matches->size() != 1) throw EmbeddedFontUnsupported("同一文本与字体定义必须唯一匹配内嵌字形");
  const auto subset = matches->front();
  for (const auto& diagnostic : validate_standard_object(doc_, subset, true))
    if (diagnostic.severity == "blocking") throw std::runtime_error(diagnostic.message);
  const auto font = ids_.at(disa_xml_text(doc_, text, "FontDefinition").value_or(""));
  const auto size = disa_xml_number(doc_, text, "FontSize").value_or(1);
  const auto width = disa_xml_number(doc_, subset, "Width").value_or(0) * size;
  const auto height = disa_xml_number(doc_, subset, "Height").value_or(0) * size;
  if (!std::isfinite(size) || size <= 0 || !std::isfinite(width) || width <= 0 || !std::isfinite(height) || height <= 0)
    throw std::runtime_error("内嵌字形的字号和宽高必须为有限正数");
  std::optional<std::array<double, 4>> inverted;
  const auto expansions = disa_xml_children(doc_, text, "InvertedExpansion");
  if (!expansions.empty()) {
    if (expansions.size() != 4) throw std::runtime_error("反相扩展必须同时提供上右下左四个值");
    const auto raw = values(doc_, text, "InvertedExpansion");
    inverted = std::array{-std::stod(raw[3]), -std::stod(raw[2]), width + std::stod(raw[1]), height + std::stod(raw[0])};
    if ((*inverted)[0] >= (*inverted)[2] || (*inverted)[1] >= (*inverted)[3])
      throw EmbeddedFontUnsupported("反相扩展后的退化或反向矩形尚无等价投影");
  }
  const auto shapes = values(doc_, subset, "FontShape");
  if (shapes.empty()) throw std::runtime_error("内嵌字形至少需要一个FontShape");
  DisaFootprintRecordSet records;
  std::deque<std::string> pending(shapes.begin(), shapes.end());
  std::unordered_set<std::string> visited;
  while (!pending.empty()) {
    consume(work);
    auto id = std::move(pending.front()); pending.pop_front();
    if (!visited.insert(id).second) continue;
    if (!ids_.contains(id)) throw std::runtime_error("内嵌字形缺少引用: " + id);
    const auto node = ids_.at(id);
    for (const auto& error : validate_standard_object(doc_, node, true))
      if (error.severity == "blocking") throw std::runtime_error(error.message);
    read_geometry(doc_, node, size, records);
    for (const auto field : {"Curve", "Outline", "Hole"})
      for (const auto& ref : values(doc_, node, field)) pending.push_back(ref);
  }
  DisaSymbolMaps maps;
  maps.rectangles = index(records.rectangles); maps.circles = index(records.circles);
  maps.line_segments = index(records.line_segments); maps.arcs = index(records.arcs);
  maps.polycurves = index(records.polycurves); maps.ellipses = index(records.ellipses);
  maps.elliptic_arcs = index(records.elliptic_arcs); maps.beziers = index(records.beziers); maps.ngons = index(records.ngons);
  for (const auto& stroke : records.strokes)
    if (!maps.line_segments.contains(stroke.curve))
      throw EmbeddedFontUnsupported("弯曲或组合Stroke内嵌字形的偏移面尚未实现");
  EmbeddedText result;
  const auto align = disa_xml_text(doc_, font, "Align").value_or("Center");
  const double dx = align.ends_with("Left") ? 0 : align.ends_with("Right") ? -width : -width / 2;
  const double dy = align.starts_with("Bottom") ? 0 : align.starts_with("Top") ? -height : -height / 2;
  const auto origin = disa_xml_children(doc_, text, "OriginPoint");
  const Point2D at = origin.empty() ? Point2D{} : Point2D{disa_xml_number(doc_, origin.front(), "X").value_or(0),
                                                         disa_xml_number(doc_, origin.front(), "Y").value_or(0)};
  const auto angle = disa_xml_number(doc_, text, "Rotation").value_or(0);
  const auto mirror = disa_xml_bool(doc_, text, "Mirror").value_or(false);
  std::vector<DisaFaceGeometry> faces;
  for (const auto& shape : shapes) {
    auto face = sample_disa_face(shape, records, maps, max_segments, work);
    validate_disa_face(face, work);
    faces.push_back(std::move(face));
  }
  if (inverted || faces.size() > 1) {
    auto polygons = font_face_boolean(faces, inverted, max_segments, work);
    faces.clear();
    for (auto& polygon : polygons) faces.push_back({.outline = std::move(polygon)});
  }
  for (auto& face : faces) {
    const auto transform = [&](std::vector<Point2D>& ring) {
      for (auto& point : ring) {
        consume(work);
        point = rotate_translate({(point.x + dx) * (mirror ? -1 : 1), point.y + dy}, at, angle);
      }
    };
    transform(face.outline);
    for (auto& hole : face.holes) transform(hole);
    validate_disa_face(face, work);
    auto pieces = decompose_disa_face(face, max_segments, work);
    if (result.polygons.size() + pieces.size() > max_segments)
      throw GeometryResourceLimit("内嵌字形分解片数超过预算");
    for (auto& piece : pieces) result.polygons.push_back(std::move(piece));
  }
  return result;
}

std::vector<std::pair<std::string, std::string>> DisaEmbeddedFonts::definition(std::size_t text) const {
  const auto* matches = find(text);
  if (!matches || matches->size() != 1) throw std::runtime_error("内嵌字形匹配不唯一");
  const auto subset = matches->front();
  const auto font = ids_.at(disa_xml_text(doc_, text, "FontDefinition").value_or(""));
  std::vector<std::pair<std::string, std::string>> result;
  // 精确文本参数与源归属留在既有语义property；不保存整份XML。
  for (const auto& [prefix, node] : std::vector<std::pair<std::string, std::size_t>>{
      {"Text2D/", text}, {"FontDefinition/", font}, {"FontSubsetting/", subset}}) {
    std::map<std::string, unsigned> counts;
    for (const auto child : doc_.nodes[node].children) {
      if (doc_.nodes[child].type != DisaXmlNodeType::Element) continue;
      const auto& name = doc_.nodes[child].name;
      auto key = prefix + name;
      if (name == "FontShape" || name == "InvertedExpansion") key += "/" + std::to_string(counts[name]++);
      if (name == "OriginPoint") {
        for (const auto axis : {"X", "Y"})
          result.emplace_back(key + "/" + axis, disa_xml_text(doc_, child, axis).value_or("0"));
      } else {
        std::string value;
        for (const auto i : doc_.nodes[child].children)
          if (doc_.nodes[i].type == DisaXmlNodeType::Text || doc_.nodes[i].type == DisaXmlNodeType::CData) value += doc_.nodes[i].text;
        result.emplace_back(key, std::move(value));
      }
    }
  }
  return result;
}
}
