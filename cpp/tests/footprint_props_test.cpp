#include "disa_converter/converter.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
constexpr auto key = "PACKAGE_HEIGHT_MAX";

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

std::string source(const std::string& props, const std::string& extra = {},
                   const std::string& shapes = {}) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Footprint><ID>f</ID><Name>height</Name>" + shapes + props + "</Footprint>" + extra + "</root>";
}

std::string props(const std::string& value = " 55.1181mil ") {
  return "<props><PACKAGE_HEIGHT_MAX>" + value + "</PACKAGE_HEIGHT_MAX></props>";
}

std::string attribute(const std::string& id, const std::string& value) {
  return "<Text2D><ID>t" + id + "</ID><Text>height label " + id + "</Text>"
      "<OriginPoint><X>1</X><Y>2</Y></OriginPoint><FontSize>1</FontSize></Text2D>"
      "<FootprintAttribute><ID>" + id + "</ID><Key>PACKAGE_HEIGHT_MAX</Key><Value>" + value +
      "</Value><Text>t" + id + "</Text><Layer>TopSilkscreenLayer</Layer>"
      "<KeyVisible>false</KeyVisible><ValueVisible>true</ValueVisible></FootprintAttribute>";
}

CliResult convert(const std::string& xml, bool footprint = true) {
  ConversionRequest request{};
  request.input_name = footprint ? "height.dfoo" : "height.dsym";
  return run_conversion(request, xml);
}

template <typename Result>
std::size_t count(const Result& result, std::string_view code, std::string_view severity) {
  return static_cast<std::size_t>(std::count_if(result.diagnostics.begin(), result.diagnostics.end(),
      [&](const auto& diagnostic) { return diagnostic.code == code && diagnostic.severity == severity; }));
}

bool headed(const SExprNode& node, std::string_view name) {
  return node.is_list() && !node.items.empty() && node.items.front().value == name;
}

void compatible() {
  for (const auto& value : {std::string(" 55.1181mil "), std::string("0.65mm"), std::string("height &amp; note")}) {
    const auto xml = source(props(value));
    const auto parsed = parse_disa_footprint_package_xml(xml);
    require(!has_blocking_footprint_diagnostic(parsed) && parsed.ir.footprints.size() == 1,
            "直接解析必须接纳已确认高度扩展");
    const auto& footprint = parsed.ir.footprints.front();
    require(footprint.attributes.empty() && footprint.properties.size() == 1,
            "高度只能成为业务property，不能补造文字或属性图元");
    require(footprint.properties.front().key == key && footprint.properties.front().value ==
        (value == "height &amp; note" ? "height & note" : value), "单位与XML解码后的原值必须保留");
    require(count(parsed, "FOOTPRINT_PROPERTY_COMPATIBILITY", "warning") == 1,
            "直接解析必须明确告警非标准属性兼容");
    const auto result = convert(xml);
    require(result.ok && result.artifacts.size() == 1 &&
        count(result, "FOOTPRINT_PROPERTY_COMPATIBILITY", "warning") == 1,
        "CLI链路必须成功且兼容告警不重复");
    require(result.artifacts.front().content.find("PACKAGE_HEIGHT_MAX") != std::string::npos,
            "业务property必须进入GFTP");
  }
  const auto clean = convert(source({}));
  require(clean.ok && count(clean, "FOOTPRINT_PROPERTY_COMPATIBILITY", "warning") == 0,
          "无扩展输入不应增加兼容告警");
  auto prefixed = source(props());
  const auto at = prefixed.find("<props>");
  prefixed.replace(at, 7, "<p:props xmlns:p=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">");
  prefixed.replace(prefixed.find("</props>"), 8, "</p:props>");
  require(convert(prefixed).ok, "标准命名空间的合法前缀不能被误拒绝");
}

void collisions() {
  const auto xml = source(props("1mil"), attribute("a", "1mil") + attribute("b", "1mil"),
                          "<Shapes>a</Shapes><Shapes>b</Shapes>");
  const auto parsed = parse_disa_footprint_package_xml(xml);
  require(!has_blocking_footprint_diagnostic(parsed), "同值业务属性应兼容");
  require(parsed.ir.footprints.front().properties.size() == 1 &&
      parsed.ir.footprints.front().attributes.size() == 2, "只去重property，不删除真实属性文字");
  const auto result = convert(xml);
  require(result.ok, "同值碰撞必须能导出");
  const auto target = parse_s_expr_document(result.artifacts.front().content).expressions.front();
  std::size_t properties = 0, labels = 0;
  for (const auto& item : target.items) {
    if (headed(item, "property") && item.items.size() > 2 && item.items[1].value == key) ++properties;
    if (headed(item, "fp_text") && item.items.size() > 2 && item.items[1].value == "user") ++labels;
  }
  require(properties == 1 && labels == 2, "导出必须保留两份源文字且高度只出现一次");
  const auto conflict = source(props("1mil"), attribute("a", "2mil"), "<Shapes>a</Shapes>");
  require(has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(conflict)), "直接解析必须拒绝异值碰撞");
  const auto rejected = convert(conflict);
  require(!rejected.ok && rejected.artifacts.empty() &&
      count(rejected, "CONFLICTING_FOOTPRINT_PROPERTY", "blocking") == 1, "异值不能静默覆盖");
}

void rejects() {
  for (const auto& invalid : {
      props() + props(), std::string("<props/>"),
      std::string("<props><PACKAGE_HEIGHT_MAX>1</PACKAGE_HEIGHT_MAX><PACKAGE_HEIGHT_MAX>1</PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props><OTHER>1</OTHER></props>"),
      std::string("<props><PACKAGE_HEIGHT_MAX><X>1</X></PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props extra=\"1\"><PACKAGE_HEIGHT_MAX>1</PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props><PACKAGE_HEIGHT_MAX extra=\"1\">1</PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props xmlns=\"urn:other\"><PACKAGE_HEIGHT_MAX>1</PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props><PACKAGE_HEIGHT_MAX xmlns=\"urn:other\">1</PACKAGE_HEIGHT_MAX></props>"),
      std::string("<props>text<PACKAGE_HEIGHT_MAX>1</PACKAGE_HEIGHT_MAX></props>")}) {
    const auto xml = source(invalid);
    require(has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(xml)),
            "直接解析不得放行其它props结构: " + invalid);
    const auto result = convert(xml);
    require(!result.ok && result.artifacts.empty(), "CLI不得放行其它props结构: " + invalid);
  }
  const auto symbol = "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Symbol><ID>s</ID><Name>s</Name>" + props() + "</Symbol></root>";
  require(!convert(symbol, false).ok, "高度兼容不得扩展到DSYM");
}
}  // namespace

int main() {
  try { compatible(); collisions(); rejects(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
