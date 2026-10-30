#include "disa_converter/converter.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}
std::string root(const std::string& body) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + body + "</root>";
}
std::string graphic(const std::string& fields = "", const std::string& symbol_fields = "") {
  return root("<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<SymbolShape><ID>g</ID><Shape>c</Shape>" + fields + "</SymbolShape>"
      "<Symbol><ID>s</ID><Name>fidelity</Name>" + symbol_fields +
      "<SubPart><Name>1</Name><Shapes>g</Shapes></SubPart></Symbol>");
}
CliResult convert(const std::string& source, bool footprint = false) {
  return run_conversion({.input_name = footprint ? "test.dfoo" : "test.dsym",
      .input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym"}, source);
}
void blocked(const std::string& source, const std::string& code, bool footprint = false) {
  const auto result = convert(source, footprint);
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty(), "失败不得发布产物");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& d) {
    return d.code == code && d.severity == "blocking";
  }), "缺少预期诊断: " + code);
}
void no_loss_is_success() {
  require(convert(graphic()).ok, "中性标准符号应成功");
  blocked(graphic("<FillStyle>Grid</FillStyle>"), "TARGET_SEMANTICS_UNCONFIRMED");
  const auto phantom = convert(graphic("<LineStyle>Phantom</LineStyle>"));
  require(phantom.ok && phantom.exit_code == 0 && phantom.artifacts.size() == 1 &&
      phantom.artifacts.front().content.find("(type dash_dot_dot)") != std::string::npos &&
      std::count_if(phantom.diagnostics.begin(), phantom.diagnostics.end(), [](const auto& d) {
        return d.severity == "warning" && d.code == "PHANTOM_LINE_STYLE_UNVERIFIED" &&
            d.message.find("对象 g:") != std::string::npos &&
            d.message.find("Genesis 导入和显示尚未验证") != std::string::npos &&
            d.message.find("$.SymbolShape[0].LineStyle[0]") != std::string::npos;
      }) == 1, "Phantom须保留双点划线并明确目标显示未验证");
  blocked(graphic("<LineStyle>phantom</LineStyle>"), "INVALID_DISA_ENUM");
  const auto netport = convert(graphic("", "<Purpose>Netport</Purpose>"));
  require(netport.ok && netport.artifacts.size() == 1 &&
      std::any_of(netport.diagnostics.begin(), netport.diagnostics.end(), [](const auto& diagnostic) {
        return diagnostic.code == "NETPORT_SEMANTICS_PRESERVED" &&
            diagnostic.message.find("层次连接") != std::string::npos;
      }), "Netport保留库数据并明确层次连接行为边界");
  const auto netflag = convert(graphic("", "<Purpose>Netflag</Purpose>"));
  require(netflag.ok && netflag.artifacts.size() == 1 &&
      std::any_of(netflag.diagnostics.begin(), netflag.diagnostics.end(), [](const auto& diagnostic) {
        return diagnostic.severity == "warning" && diagnostic.code == "NETFLAG_SEMANTICS_PRESERVED";
      }), "Netflag须保留用途并明确网络连接行为未验证");
  const auto drawing = convert(graphic("", "<Purpose>Drawing</Purpose>"));
  require(drawing.ok && drawing.artifacts.size() == 1 &&
      std::any_of(drawing.diagnostics.begin(), drawing.diagnostics.end(), [](const auto& diagnostic) {
        return diagnostic.severity == "warning" && diagnostic.code == "DRAWING_STATIC_EXPORT";
      }), "Drawing静态导出须成功并明确模板行为未验证");
  blocked(graphic("<Mirror>true</Mirror>"), "TARGET_SEMANTICS_UNCONFIRMED");
  require(convert(graphic("<Mirror>false</Mirror>", "<Purpose>Component</Purpose>")).ok,
          "中性值不得被误当作目标缺失");
}
void source_constraints() {
  const std::string line = "<LineSegment2D><ID>l</ID><StartPoint><X>0</X><Y>0</Y></StartPoint>"
      "<EndPoint><X>1</X><Y>0</Y></EndPoint></LineSegment2D>";
  for (const auto* geometry : {
      "<Rectangle><ID>x</ID><Width>1</Width><Height>1</Height></Rectangle>",
      "<Circle2D><ID>x</ID><Radius>1</Radius></Circle2D>",
      "<Ellipse2D><ID>x</ID><RadiusX>1</RadiusX><RadiusY>1</RadiusY></Ellipse2D>",
      "<NGON><ID>x</ID><Radius>1</Radius><Sides>4</Sides></NGON>",
      "<Polycurve2D><ID>x</ID><Curve>l</Curve></Polycurve2D>"}) {
    for (const auto* owner : {"Polycurve2D", "Stroke"}) {
      if (std::string_view(owner) == "Polycurve2D" && std::string_view(geometry).starts_with("<Rectangle>"))
        continue;  // 矩形作为曲线引用已由原始XML兼容测试覆盖。
      const auto object = "<" + std::string(owner) + "><ID>p</ID><Curve>x</Curve></" + owner + ">";
      blocked(root(line + geometry + object + "<Symbol><ID>s</ID><Name>x</Name></Symbol>"),
              "INVALID_DISA_REFERENCE_TYPE");
    }
  }
  blocked(root("<Donut><ID>d</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
      "<InnerRadius>2</InnerRadius><OuterRadius>1</OuterRadius></Donut>"
      "<Symbol><ID>s</ID><Name>x</Name></Symbol>"), "INVALID_DISA_GEOMETRY");
  blocked(root("<Text2D><ID>t</ID><Text>x</Text><InvertedExpansion>1</InvertedExpansion></Text2D>"
      "<Symbol><ID>s</ID><Name>x</Name></Symbol>"), "INVALID_DISA_CARDINALITY");
  blocked(root("<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>A</Name></SubPart>"
      "<SubPart><Name>A</Name></SubPart></Symbol>"), "INVALID_DISA_CARDINALITY");
  blocked(root("<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<PadStack><ID>ps</ID><Name>x</Name><PadStackType>ThroughPad</PadStackType>"
      "<Drill><HoleShape>c</HoleShape></Drill></PadStack>"
      "<Footprint><ID>fp</ID><Name>x</Name></Footprint>"), "INVALID_DISA_CARDINALITY", true);
  blocked(root("<Arc2D><ID>a</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius>"
      "<StartAngle>1</StartAngle><EndAngle>1</EndAngle></Arc2D>"
      "<Symbol><ID>s</ID><Name>x</Name></Symbol>"), "INVALID_DISA_GEOMETRY");
  blocked(root("<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<Polygon2D><ID>face</ID><Outline>c</Outline></Polygon2D>"
      "<SymbolShape><ID>g</ID><Shape>face</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>1</Name><Shapes>g</Shapes></SubPart></Symbol>"),
      "INVALID_DISA_REFERENCE_TYPE");
  blocked(root("<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<Polygon2D><ID>inner</ID><Outline>c</Outline></Polygon2D>"
      "<Polygon2D><ID>outer</ID><Outline>inner</Outline></Polygon2D>"
      "<Footprint><ID>f</ID><Name>x</Name></Footprint>"), "INVALID_DISA_REFERENCE_TYPE", true);
  const auto face = convert(root("<Donut><ID>d</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint>"
      "<InnerRadius>1</InnerRadius><OuterRadius>2</OuterRadius></Donut>"
      "<FootprintRegion><ID>r</ID><Shape>d</Shape><RegionType>Keepout</RegionType><Layer>TopLayer</Layer>"
      "<ProhibitedOption>Pad</ProhibitedOption></FootprintRegion>"
      "<Footprint><ID>f</ID><Name>x</Name><Shapes>r</Shapes></Footprint>"), true);
  require(face.ok && face.artifacts.size() == 1 && std::none_of(face.diagnostics.begin(), face.diagnostics.end(), [](const auto& d) {
    return d.code == "INVALID_DISA_REFERENCE_TYPE";
  }), "合法Donut区域必须转换为保留内洞的实际规则面");
}
}
int main() {
  try { no_loss_is_success(); source_constraints(); }
  catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
