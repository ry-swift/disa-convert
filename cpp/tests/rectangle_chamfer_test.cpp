#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "../src/disa_rectangle_geometry.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace disa_converter;
namespace {
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
template <typename Diagnostic>
bool has(const std::vector<Diagnostic>& diagnostics, std::string_view code) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
std::string source_for(bool footprint) {
  if (footprint) {
    std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/standard-smd.dfoo");
    require(bool(file), "缺少标准封装夹具");
    return {std::istreambuf_iterator<char>(file), {}};
  }
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Rectangle><ID>r</ID><Width>2</Width><Height>1</Height></Rectangle>"
      "<SymbolShape><ID>sh</ID><Shape>r</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>corners</Name><SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol></root>";
}
std::string variant(std::string source, std::string_view kind, std::string_view x, std::string_view y) {
  std::string fields = "<ChamferX>" + std::string(x) + "</ChamferX><ChamferY>" + std::string(y) + "</ChamferY>";
  for (const auto* corner : {"ChamferUL", "ChamferUR", "ChamferLL", "ChamferLR"})
    fields += "<" + std::string(corner) + ">" + std::string(kind) + "</" + corner + ">";
  source.insert(source.find("</Rectangle>"), fields);
  return source;
}
CliResult convert(const std::string& source, bool footprint) {
  ConversionRequest request{};
  request.input_name = footprint ? "corners.dfoo" : "corners.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  return run_conversion(request, source);
}
void blocked(const CliResult& result, std::string_view code) {
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has(result.diagnostics, code),
          "转换必须明确阻断且没有半成品: " + std::string(code));
}
void source_variants() {
  for (const bool footprint : {false, true}) {
    const auto source = source_for(footprint);
    const auto baseline = convert(source, footprint);
    require(baseline.ok, "普通矩形应能转换");
    for (const auto* kind : {"0", "1", "Elliptic", "LineSgement", " \t0\n"}) {
      const auto nonzero = variant(source, kind, "0.29", "0.29");
      const auto result = convert(nonzero, footprint);
      const bool elliptic = std::string_view(kind) != "1" && std::string_view(kind) != "LineSgement";
      require(result.ok && result.artifacts.size() == 1, "有目标表达的倒角必须实际生成几何");
      require(result.artifacts.front().content != baseline.artifacts.front().content, "活动倒角不得仍输出普通矩形");
      if (footprint && elliptic)
        require(result.artifacts.front().content.find("(custom") != std::string::npos,
                "一般圆角必须生成完整custom边界");
      const auto zero_source = variant(source, kind, "0", "0");
      const auto zero = convert(zero_source, footprint);
      require(zero.ok && zero.artifacts.size() == 1 &&
          zero.artifacts.front().content == baseline.artifacts.front().content,
          "双零倒角必须与普通矩形等价");
      if (std::string_view(kind) == "0" || std::string_view(kind) == "1")
        require(has(zero.diagnostics, "DISA_LEGACY_COMPATIBILITY"), "数字角类型须披露兼容告警");
      if (footprint) require(!has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(zero_source)), "独立DFOO解析应接受双零倒角");
      else require(!has_blocking_disa_diagnostic(parse_disa_symbol_package_xml(zero_source)), "独立DSYM解析应接受双零倒角");
      const auto flat = convert(variant(source, kind, "0", "0.29"), footprint);
      require(flat.ok && flat.artifacts.front().content == baseline.artifacts.front().content,
              "单轴为零时倒角边界与普通矩形等价");
    }
    for (const auto* invalid : {"2", "-1", "false", "", "0.0", "Elliptical"})
      blocked(convert(variant(source, invalid, "0", "0"), footprint), "INVALID_DISA_ENUM");
    auto duplicate = variant(source, "0", "0", "0");
    duplicate.insert(duplicate.find("</Rectangle>"), "<ChamferUL>0</ChamferUL>");
    blocked(convert(duplicate, footprint), "INVALID_DISA_CARDINALITY");
    blocked(convert(variant(source, "<Value>0</Value>", "0", "0"), footprint), "INVALID_DISA_SCALAR");
    blocked(convert(variant(source, "0", "nan", "0"), footprint), "INVALID_DISA_NUMBER");
    auto missing = variant(source, "0", "0", "0");
    missing.erase(missing.find("<ChamferY>0</ChamferY>"), std::string("<ChamferY>0</ChamferY>").size());
    require(convert(missing, footprint).ok, "缺省倒角尺寸按规范默认零");
    auto inactive = source;
    inactive.insert(inactive.find("</Rectangle>"), "<ChamferX>0.29</ChamferX><ChamferY>0.29</ChamferY>");
    const auto no_corners = convert(inactive, footprint);
    require(no_corners.ok && no_corners.artifacts.front().content == baseline.artifacts.front().content,
            "未声明角类型时非零尺寸不能改变矩形或触发误拒绝");
    blocked(convert(variant(source, "1", "-0.1", "0"), footprint), "INVALID_DISA_GEOMETRY");
    blocked(convert(variant(source, "1", "0.2", "0.6"), footprint), "INVALID_DISA_GEOMETRY");
    auto mixed = variant(source, "0", "0", "0");
    const std::string upper_right = "<ChamferUR>0</ChamferUR>";
    mixed.replace(mixed.find(upper_right), upper_right.size(), "<ChamferUR>1</ChamferUR>");
    require(convert(mixed, footprint).ok, "四角可独立使用已知类型");
    auto unrelated = source;
    unrelated.insert(unrelated.find(footprint ? "</Footprint>" : "</Symbol>"), "<Purpose>0</Purpose>");
    blocked(convert(unrelated, footprint), "INVALID_DISA_ENUM");
  }
}

double area(const std::vector<Point2D>& points) {
  double sum = 0;
  for (std::size_t i = 1; i < points.size(); ++i)
    sum += points[i - 1].x * points[i].y - points[i].x * points[i - 1].y;
  return std::abs(sum) / 2;
}
template <typename Exception, typename Function>
void rejects(Function run, const char* message) {
  try { run(); }
  catch (const Exception&) { return; }
  throw std::runtime_error(message);
}
void outline_geometry() {
  using namespace disa_converter::detail;
  DisaSymbolRectangleRecord rectangle{};
  rectangle.position = {3, 4}; rectangle.width = 2; rectangle.height = 1;
  rectangle.chamfer_x = 0.2; rectangle.chamfer_y = 0.1;
  const auto ordinary = rectangle_outline(rectangle);
  require(ordinary.size() == 5 && area(ordinary) == 2, "无活动角须保留矩形完整面积");
  rectangle.corners[0] = DisaRectangleCorner::LineSegment;
  const auto single = rectangle_outline(rectangle);
  require(single.size() == 6 && std::abs(area(single) - 1.99) < 1e-12,
          "单角切除面积须与源尺寸对应，其余三个角不能被切除");
  rectangle.corners.fill(DisaRectangleCorner::LineSegment);
  const auto bevel = rectangle_outline(rectangle);
  require(bevel.size() == 9 && std::abs(area(bevel) - 1.96) < 1e-12, "四角直线切角面积错误");
  rectangle.rotation = 1.1;
  require(std::abs(area(rectangle_outline(rectangle)) - 1.96) < 1e-12, "绕源位置旋转不得改变切角面积");
  rectangle.corners.fill(DisaRectangleCorner::Elliptic);
  const auto rounded = rectangle_outline(rectangle);
  constexpr double pi = 3.14159265358979323846;
  require(rounded.size() > bevel.size() && std::abs(area(rounded) - (2 - 0.02 * (4 - pi))) < 0.001,
          "椭圆角轮廓面积须符合解析几何误差界");
  rejects<GeometryResourceLimit>([&] { (void)rectangle_outline(rectangle, 3); }, "圆角不得突破分段预算");
  std::size_t work = 0;
  rejects<GeometryResourceLimit>([&] { (void)rectangle_outline(rectangle, 4096, &work); }, "圆角须消耗共享计算预算");
  rectangle.chamfer_y = 0;
  require(rectangle_outline(rectangle).size() == 5, "退化圆角须回到普通矩形");
  rectangle.chamfer_y = 0.6;
  rejects<std::runtime_error>([&] { (void)rectangle_outline(rectangle); }, "相邻倒角重叠必须拒绝");
}

void drawing_routes() {
  const std::string source = "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Rectangle><ID>r</ID><Position><X>2</X><Y>3</Y></Position><Width>2</Width><Height>1</Height><Rotation>0.3</Rotation></Rectangle>"
      "<FootprintLine><ID>line</ID><Shape>r</Shape><Layer>TopSilkscreenLayer</Layer><LineWidth>0.1</LineWidth></FootprintLine>"
      "<Polygon2D><ID>polygon</ID><Outline>r</Outline></Polygon2D>"
      "<FootprintRegion><ID>fill</ID><Shape>polygon</Shape><RegionType>Fill</RegionType><Layer>TopLayer</Layer></FootprintRegion>"
      "<Footprint><ID>fp</ID><Name>chamfer-drawing</Name><Shapes>line</Shapes><Shapes>fill</Shapes></Footprint></root>";
  for (const auto* kind : {"LineSgement", "Elliptic"}) {
    const auto converted = convert(variant(source, kind, "0.2", "0.1"), true);
    require(converted.ok && converted.artifacts.size() == 1, "封装线与Fill须共用完整倒角轮廓");
    const auto package = parse_disa_footprint_package_xml(variant(source, kind, "0.2", "0.1"));
    require(!has_blocking_footprint_diagnostic(package) && package.ir.footprints.front().lines.size() >= 8,
            "活动角轮廓不得仍保留原四条直线");
  }
}
void unreferenced_source_constraints() {
  auto source = source_for(false);
  source.insert(source.find('>'), " xmlns:d=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\"");
  source.insert(source.find("</root>"),
      "<d:Rectangle><d:ID>unused</d:ID><d:Width>2</d:Width><d:Height>1</d:Height>"
      "<d:ChamferX>0.2</d:ChamferX><d:ChamferY>0.6</d:ChamferY>"
      "<d:ChamferUL>LineSgement</d:ChamferUL><d:ChamferLL>LineSgement</d:ChamferLL></d:Rectangle>");
  const auto result = convert(source, false);
  blocked(result, "INVALID_DISA_GEOMETRY");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.code == "INVALID_DISA_GEOMETRY" && diagnostic.message.find("d:Rectangle") != std::string::npos;
  }), "未引用的非法活动角也须校验，并保留源QName诊断路径");
}
}  // namespace
int main() {
  try { source_variants(); outline_geometry(); drawing_routes(); unreferenced_source_constraints(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
