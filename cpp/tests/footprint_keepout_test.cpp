#include "disa_converter/converter.hpp"
#include "disa_converter/string_utils.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace disa_converter;
namespace {
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
bool headed(const SExprNode& node, std::string_view name) {
  return node.is_list() && !node.items.empty() && node.items.front().value == name;
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  const auto found = std::find_if(node.items.begin(), node.items.end(), [&](const auto& item) {
    return headed(item, name);
  });
  require(found != node.items.end(), "缺少目标节点");
  return *found;
}
std::string document(std::string contents, std::string shapes) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + contents +
      "<Footprint><ID>f</ID><Name>native-keepout</Name><Purpose>Component</Purpose>" + shapes + "</Footprint></root>";
}
const std::string circle = "<Circle2D><ID>outline</ID><CenterPoint><X>2</X><Y>3</Y></CenterPoint>"
    "<Radius>1</Radius></Circle2D>";
std::string region(std::string geometry = circle, std::string layer = "TopLayer", std::string options = {},
                   std::string type = "Keepout", std::string hole = {}) {
  return document(geometry + "<Polygon2D><ID>face</ID><Outline>outline</Outline>" + hole +
      "</Polygon2D><FootprintRegion><ID>rule</ID><Depth>0</Depth><Layer>" + layer +
      "</Layer><RegionType>" + type + "</RegionType><Shape>face</Shape>" + options +
      "</FootprintRegion>", "<Shapes>rule</Shapes>");
}
CliResult convert(const std::string& source) {
  ConversionRequest request{};
  request.input_name = "keepout.dfoo"; request.input_format = "disa-xml-dfoo";
  return run_conversion(request, source);
}
SExprNode output(const CliResult& result) {
  std::string failure;
  for (const auto& diagnostic : result.diagnostics) failure += diagnostic.code + ":" + diagnostic.message + "\n";
  if (!result.ok || result.artifacts.size() != 1) throw std::runtime_error(failure);
  return parse_s_expr_document(result.artifacts.front().content).expressions.front();
}
void blocked(const CliResult& result, std::string_view code = "TARGET_SEMANTICS_UNCONFIRMED") {
  require(!result.ok && result.artifacts.empty(), "不完整区域规则不得生成产物");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& diagnostic) {
    return diagnostic.severity == "blocking" && diagnostic.code == code;
  }), "不完整区域规则必须说明原因");
}

void preserves_every_supported_rule_flag_and_layer_scope() {
  constexpr std::array source_flags{"Route", "Via", "Pad", "Pour"};
  constexpr std::array target_flags{"tracks", "vias", "pads", "copperpour"};
  for (const auto* layer : {"TopLayer", "BottomLayer", "MultipleLayer", "KEEPOUT"}) {
    const bool alias = std::string_view(layer) == "KEEPOUT";
    for (unsigned mask = 0; mask < 16; ++mask) {
      std::string options;
      for (unsigned i = 0; i < source_flags.size(); ++i)
        if (mask & (1U << i)) options += "<ProhibitedOption>" + std::string(source_flags[i]) + "</ProhibitedOption>";
      const auto result = convert(region(circle, layer, options));
      if (alias && !mask) {
        blocked(result);
        continue;
      }
      const auto target = output(result);
      const auto warnings = std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
        return d.severity == "warning" && d.code == "FOOTPRINT_KEEPOUT_LAYER_COMPATIBILITY";
      });
      require(warnings == (alias ? 1 : 0), "仅 KEEPOUT 别名应报告一次兼容告警");
      const auto& keepout = child(target, "keepout");
      for (unsigned i = 0; i < target_flags.size(); ++i)
        require(child(keepout, target_flags[i]).items.at(1).value == ((mask & (1U << i)) ? "not_allowed" : "allowed"),
                "每个规则对象必须独立保留，不能扩张或缩小禁止范围");
      require(child(keepout, "footprints").items.at(1).value == "allowed", "不能擅自增加元件禁入规则");
      const auto& subclass = child(keepout, "subclass");
      const auto expected = std::string_view(layer) == "TopLayer" ? "0" :
          std::string_view(layer) == "BottomLayer" ? "127" : "-3";
      require(subclass.items.at(1).value == "19" && subclass.items.at(2).value == expected, "层范围必须按真实原生编号映射");
      const auto& boundary = child(keepout, "boundary");
      require(child(boundary, "shape").items.at(1).value == "Circle", "圆形禁布区必须保留原生圆边界");
      const auto& center = child(child(boundary, "parameters"), "at");
      require(center.items.at(1).value == "2" && center.items.at(2).value == "-3", "圆中心必须正确翻转Y");
      require(child(child(boundary, "arc"), "radius").items.at(1).value == "1", "圆半径不得改成近似多边形");
      require(result.metrics.graphic_count == 1, "规则区域必须计入图形指标");
      require(std::none_of(target.items.begin(), target.items.end(), [](const auto& item) { return headed(item, "fp_line"); }),
              "禁布规则不能退化成普通轮廓线");
    }
  }
}

std::string lines(const std::vector<std::array<int, 2>>& points) {
  std::string geometry, references;
  for (std::size_t i = 1; i < points.size(); ++i) {
    const auto id = "line-" + std::to_string(i);
    geometry += "<LineSegment2D><ID>" + id + "</ID><StartPoint><X>" + std::to_string(points[i - 1][0]) +
        "</X><Y>" + std::to_string(points[i - 1][1]) + "</Y></StartPoint><EndPoint><X>" +
        std::to_string(points[i][0]) + "</X><Y>" + std::to_string(points[i][1]) + "</Y></EndPoint></LineSegment2D>";
    references += "<Curve>" + id + "</Curve>";
  }
  return geometry + "<Polycurve2D><ID>outline</ID>" + references + "</Polycurve2D>";
}

void supports_simple_polygon_and_convex_boundaries() {
  const auto check = [](const std::string& geometry, std::size_t expected = 0) {
    const auto target = output(convert(region(geometry, "TopLayer", "<ProhibitedOption>Pad</ProhibitedOption>")));
    const auto& boundary = child(child(target, "keepout"), "boundary");
    require(child(boundary, "shape").items.at(1).value == "Polygon", "非圆边界须使用原生Polygon");
    std::vector<const SExprNode*> edges;
    for (const auto& item : boundary.items) if (headed(item, "line")) edges.push_back(&item);
    require(edges.size() >= 3 && (!expected || edges.size() == expected), "区域边数必须完整");
    const auto& start = child(*edges.front(), "start");
    const auto& end = child(*edges.back(), "end");
    require(start.items.at(1).value == end.items.at(1).value && start.items.at(2).value == end.items.at(2).value,
            "开放Polygon外环须显式补齐闭合边");
  };
  check("<Rectangle><ID>outline</ID><Position><X>-1</X><Y>1</Y></Position>"
      "<Width>2</Width><Height>2</Height><Rotation>0</Rotation></Rectangle>", 4);
  check("<NGON><ID>outline</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>2</Radius>"
      "<Sides>5</Sides><Rotation>0</Rotation><IsCircumscribed>true</IsCircumscribed></NGON>", 5);
  check("<Ellipse2D><ID>outline</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><RadiusX>2</RadiusX>"
      "<RadiusY>1</RadiusY><AxisX><X>1</X><Y>0</Y></AxisX></Ellipse2D>");
  check(lines({{{0, 0}}, {{2, 0}}, {{2, 2}}, {{1, 1}}, {{0, 2}}}), 5);
  blocked(convert(region(lines({{{0, 0}}, {{2, 2}}, {{0, 2}}, {{2, 0}}}))), "INVALID_FOOTPRINT_GEOMETRY");
}

std::string semantic_value(const SExprNode& target, std::string_view suffix) {
  for (const auto& item : target.items)
    if (headed(item, "property") && item.items.size() == 3 && ends_with(item.items[1].value, suffix))
      return item.items[2].value;
  throw std::runtime_error("区域语义属性丢失");
}

void maps_only_explicit_keepout_aliases() {
  const std::string route = "<ProhibitedOption>Route</ProhibitedOption>";
  const std::string extra = "<ProhibitedOption>Region</ProhibitedOption>";
  for (const auto* layer : {"Keepout", "keepout", "KEEPOUT ", " KEEPOUT", "KEEPOUT_1"})
    blocked(convert(region(circle, layer, route)));
  blocked(convert(region(circle, "KEEPOUT", extra)));
  blocked(convert(region(circle, "KEEPOUT", extra + "<ProhibitedOption>Text</ProhibitedOption>")));
  blocked(convert(region(circle, "KEEPOUT", route + "<ProhibitedOption>Unknown</ProhibitedOption>")), "INVALID_DISA_ENUM");
  blocked(convert(region(lines({{{0, 0}}, {{2, 2}}, {{0, 2}}, {{2, 0}}}), "KEEPOUT", route)),
          "INVALID_FOOTPRINT_GEOMETRY");
  blocked(convert(region(circle, "KEEPOUT", {}, "Fill")));
  const auto keepin = output(convert(region(circle, "KEEPOUT", route, "Keepin")));
  require(child(child(keepin, "fp_line"), "layer").items[1].value == "KEEPOUT",
          "同名 Keepin 仍须保留原层名和中性边界");

  const auto hole = "<Circle2D><ID>hole</ID><CenterPoint><X>2</X><Y>3</Y></CenterPoint><Radius>0.2</Radius></Circle2D>";
  auto source = region(circle + hole, "KEEPOUT", extra + route + extra + "<ProhibitedOption>Image</ProhibitedOption>",
                       "Keepout", "<Hole>hole</Hole>");
  source.insert(source.find("</root>"), "<Footprint><ID>f2</ID><Name>shared</Name><Purpose>Component</Purpose>"
                                       "<Shapes>rule</Shapes></Footprint>");
  const auto result = convert(source);
  require(result.ok && result.artifacts.size() == 2, "多个封装共用禁布区应各自导出");
  const auto warnings = std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.severity == "warning" && d.code == "FOOTPRINT_KEEPOUT_LAYER_COMPATIBILITY" &&
           d.message.find("$.FootprintRegion.rule") != std::string::npos &&
           d.message.find("KEEPOUT") != std::string::npos && d.message.find("Route Keepout / All") != std::string::npos &&
           d.message.find("Region、Image 仅保留为属性") != std::string::npos;
  });
  require(warnings == 1, "同一源区域被重复引用或拆片时仅告警一次并列出未映射限制");
  for (const auto& artifact : result.artifacts) {
    const auto target = parse_s_expr_document(artifact.content).expressions.front();
    require(semantic_value(target, "/Layer") == "KEEPOUT" &&
            semantic_value(target, "/ProhibitedOption/0") == "Region" &&
            semantic_value(target, "/ProhibitedOption/1") == "Route" &&
            semantic_value(target, "/ProhibitedOption/2") == "Region" &&
            semantic_value(target, "/ProhibitedOption/3") == "Image", "须按源顺序保留原层及重复的禁止项");
    unsigned pieces = 0;
    for (const auto& node : target.items) if (headed(node, "keepout")) {
      ++pieces;
      require(child(node, "subclass_des").items[2].value == "All" &&
              child(node, "tracks").items[1].value == "not_allowed" &&
              child(node, "footprints").items[1].value == "allowed", "所有分片须保持全层范围和原规则");
    }
    require(pieces > 1, "有洞禁布区须保留多片几何");
  }
}

void preserves_fill_keepin_holes_and_remaining_rules() {
  for (const auto* option : {"Text", "Region", "Outline", "Image"}) {
    const auto target = output(convert(region(circle, "TopLayer",
        "<ProhibitedOption>Route</ProhibitedOption><ProhibitedOption>" + std::string(option) + "</ProhibitedOption>")));
    const auto& keepout = child(target, "keepout");
    require(child(keepout, "tracks").items[1].value == "not_allowed" &&
            child(keepout, "pads").items[1].value == "allowed", "额外规则不能扩张到无关原生禁止对象");
    require(semantic_value(target, "/ProhibitedOption/1") == option, "原生property须完整保留其它禁止对象");
  }
  const auto fill = output(convert(region(circle, "TopLayer", {}, "Fill")));
  require(headed(child(fill, "zone"), "zone") && semantic_value(fill, "/RegionType") == "Fill",
          "Fill必须有真正的原生填充几何和来源类型");
  for (const auto* layer : {"PinSolderingLayer", "DocumentLayer", "ComponentBodyLayer"}) {
    const auto named = output(convert(region(circle, layer, {}, "Fill")));
    const auto& polygon = child(named, "fp_poly");
    require(child(polygon, "layer").items[1].value == layer && child(polygon, "fill").items[1].value == "yes" &&
        semantic_value(named, "/Layer") == layer && semantic_value(named, "/RegionType") == "Fill",
        "三类Fill必须同时保留真实实心图形及原层语义");
  }
  const auto keepin = output(convert(region(circle, "DocumentLayer", "<ProhibitedOption>Pad</ProhibitedOption>", "Keepin")));
  require(semantic_value(keepin, "/RegionType") == "Keepin" &&
          semantic_value(keepin, "/ProhibitedOption/0") == "Pad", "Keepin须保留完整规则数据");
  require(std::none_of(keepin.items.begin(), keepin.items.end(), [](const auto& item) {
    return headed(item, "zone") || headed(item, "keepout");
  }) && std::any_of(keepin.items.begin(), keepin.items.end(), [](const auto& item) { return headed(item, "fp_line"); }),
          "Keepin只能输出可绑定的中性闭合边界，不能反转规则或填实");
  const auto hole = "<Circle2D><ID>hole</ID><CenterPoint><X>2</X><Y>3</Y></CenterPoint><Radius>0.2</Radius></Circle2D>";
  const auto hollow = output(convert(region(circle + hole, "TopLayer", {}, "Keepout", "<Hole>hole</Hole>")));
  require(std::count_if(hollow.items.begin(), hollow.items.end(), [](const auto& item) { return headed(item, "keepout"); }) > 1,
          "有洞规则区必须分成真正保留内洞的原生区域");
  const auto arc = "<Arc2D><ID>arc</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius>"
      "<StartAngle>0</StartAngle><EndAngle>3.141592653589793</EndAngle></Arc2D>"
      "<Polycurve2D><ID>outline</ID><Curve>arc</Curve></Polycurve2D>";
  const auto curved = output(convert(region(arc)));
  require(headed(child(curved, "keepout"), "keepout"), "混合曲线边界应有实际区域几何");
}

void distinguishes_region_mutations_and_invalid_geometry() {
  const auto before = output(convert(region(circle, "TopLayer", "<ProhibitedOption>Pad</ProhibitedOption>")));
  const auto after = output(convert(region(circle, "TopLayer", "<ProhibitedOption>Route</ProhibitedOption>")));
  require(child(child(before, "keepout"), "pads").items[1].value == "not_allowed" &&
          child(child(after, "keepout"), "pads").items[1].value == "allowed" &&
          child(child(before, "keepout"), "tracks").items[1].value == "allowed" &&
          child(child(after, "keepout"), "tracks").items[1].value == "not_allowed",
          "源规则变更必须反映到对应原生flag，不能沿用旧配置");
  blocked(convert(region(circle, "InnerLayer", "<ProhibitedOption>Pad</ProhibitedOption>")));
  const auto fill = output(convert(region(circle, "MultipleLayer", {}, "Fill")));
  const auto& polygon = child(fill, "fp_poly");
  require(child(polygon, "layer").items.at(1).value == "MultipleLayer" &&
          child(polygon, "fill").items.at(1).value == "yes" &&
          child(child(polygon, "stroke"), "width").items.at(1).value == "0" &&
          child(polygon, "pts").items.size() > 12,
          "MultipleLayer Fill须保留层、实心圆近似轮廓且不得增加线宽");
  blocked(convert(region(circle, "BottomLayer", {}, "Fill")));
  blocked(convert(region(circle, "TopLayer", "<ProhibitedOption>Pad</ProhibitedOption>", "Fill")),
          "INVALID_FOOTPRINT_GEOMETRY");
  const auto outside = "<Circle2D><ID>hole</ID><CenterPoint><X>20</X><Y>3</Y></CenterPoint><Radius>0.2</Radius></Circle2D>";
  blocked(convert(region(circle + outside, "TopLayer", {}, "Keepout", "<Hole>hole</Hole>")),
          "INVALID_FOOTPRINT_GEOMETRY");
  FootprintIR footprint;
  footprint.id = "f";
  footprint.name = "invalid-region";
  FootprintKeepoutIR invalid;
  invalid.layer = "TopLayer";
  invalid.shape = "Circle";
  invalid.radius = 0;
  footprint.keepouts.push_back(invalid);
  require(!export_gftp({{footprint}}).ok, "出口必须拒绝被篡改为零半径的IR");
}

void preserves_horizontal_font_alignment() {
  for (const auto* align : {"CenterLeft", "CenterRight"}) {
    const auto source = document("<FontDefinition><ID>font</ID><Align>" + std::string(align) +
        "</Align><FontFamily></FontFamily><Italic>false</Italic><Weight>0</Weight>"
        "<CharSpace>0</CharSpace><LineSpace>0</LineSpace><Overline>false</Overline><Underline>false</Underline>"
        "<Strikenout>false</Strikenout></FontDefinition><Text2D><ID>text</ID><FontDefinition>font</FontDefinition>"
        "<FontSize>1</FontSize><Rotation>0</Rotation><Mirror>false</Mirror><OriginPoint><X>2</X><Y>3</Y></OriginPoint>"
        "<Text>aligned label</Text></Text2D><FootprintText><ID>label</ID><Depth>0</Depth>"
        "<Layer>DocumentLayer</Layer><Text>text</Text></FootprintText>", "<Shapes>label</Shapes>");
    const auto target = output(convert(source));
    bool found = false;
    for (const auto& item : target.items) {
      if (!headed(item, "fp_text") || item.items.at(1).value != "user") continue;
      const auto& justification = child(child(item, "effects"), "justify");
      require(justification.items.at(1).value == (std::string_view(align) == "CenterLeft" ? "left" : "right"),
              "水平对齐必须原生保留");
      require(child(item, "at").items.at(1).value == "2" && child(item, "at").items.at(2).value == "-3",
              "对齐不能以猜测的文本宽度挪动锚点");
      found = true;
    }
    require(found, "必须导出完整文本内容");
  }
}
}  // namespace

int main() {
  try {
    preserves_every_supported_rule_flag_and_layer_scope();
    maps_only_explicit_keepout_aliases();
    supports_simple_polygon_and_convex_boundaries();
    preserves_fill_keepin_holes_and_remaining_rules();
    distinguishes_region_mutations_and_invalid_geometry();
    preserves_horizontal_font_alignment();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
