#include "disa_converter/converter.hpp"
#include "disa_converter/string_utils.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
bool headed(const SExprNode& node, std::string_view name) {
  return node.is_list() && !node.items.empty() && node.items.front().value == name;
}
const SExprNode* find(const SExprNode& node, std::string_view name) {
  if (headed(node, name)) return &node;
  for (const auto& item : node.items) if (const auto* found = find(item, name)) return found;
  return nullptr;
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  const auto found = std::find_if(node.items.begin(), node.items.end(), [&](const auto& item) { return headed(item, name); });
  require(found != node.items.end(), "缺少目标字体字段");
  return *found;
}
const SExprNode& footprint_text(const SExprNode& root) {
  for (const auto& item : root.items)
    if (headed(item, "fp_text") && item.items.size() > 2 && item.items[2].value == "TEXT") return item;
  throw std::runtime_error("缺少源属性文字");
}
std::string source(const std::string& fields, std::string size = "2", bool hidden = false, bool symbol = false) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<FontDefinition><ID>font</ID>" + fields + "</FontDefinition>"
      "<Text2D><ID>text</ID><FontDefinition>font</FontDefinition>" +
      (size.empty() ? "" : "<FontSize>" + size + "</FontSize>") +
      "<OriginPoint><X>1</X><Y>2</Y></OriginPoint><Text>TEXT</Text></Text2D>" +
      (symbol ? "<SymbolText><ID>shape</ID><Text>text</Text></SymbolText>"
                "<Symbol><ID>root</ID><Name>font</Name><SubPart><Name>1</Name><Shapes>shape</Shapes></SubPart></Symbol>"
              : "<FootprintAttribute><ID>shape</ID><Key>Note</Key><Value>TEXT</Value><Text>text</Text>"
                "<Layer>TopSilkscreenLayer</Layer><ValueVisible>" + std::string(hidden ? "false" : "true") +
                "</ValueVisible></FootprintAttribute><Footprint><ID>root</ID><Name>font</Name>"
                "<Shapes>shape</Shapes></Footprint>") + "</root>";
}
CliResult convert(const std::string& xml, bool symbol = false) {
  ConversionRequest request{};
  request.input_name = symbol ? "font.dsym" : "font.dfoo";
  request.input_format = symbol ? "disa-xml-dsym" : "disa-xml-dfoo";
  return run_conversion(request, xml);
}
SExprNode output(const CliResult& result) {
  std::string details;
  for (const auto& diagnostic : result.diagnostics) details += diagnostic.code + ":" + diagnostic.message + "\n";
  if (!result.ok || result.artifacts.size() != 1) throw std::runtime_error(details);
  return parse_s_expr_document(result.artifacts.front().content).expressions.front();
}
void number_is(const SExprNode& node, std::size_t index, double expected) {
  require(std::abs(std::stod(node.items.at(index).value) - expected) <= 0.00000051, "目标字体数值丢失源比例");
}
void all_nine_alignments() {
  const std::array<const char*, 9> values{"Center", "CenterLeft", "CenterRight", "TopLeft", "TopCenter",
                                         "TopRight", "BottomLeft", "BottomCenter", "BottomRight"};
  for (const std::string align : values) {
    const auto tree = output(convert(source("<Align>" + align + "</Align>")));
    const auto& effects = child(footprint_text(tree), "effects");
    const auto* justify = find(effects, "justify");
    std::vector<std::string> expected;
    if (ends_with(align, "Left")) expected.push_back("left");
    if (ends_with(align, "Right")) expected.push_back("right");
    if (starts_with(align, "Top")) expected.push_back("top");
    if (starts_with(align, "Bottom")) expected.push_back("bottom");
    require((justify ? justify->items.size() - 1 : 0) == expected.size(), "九种对齐必须逐项映射");
    for (std::size_t i = 0; i < expected.size(); ++i)
      require(justify->items[i + 1].value == expected[i], "水平或竖直对齐方向改变");
  }
}

void native_mirror_preserves_visible_and_hidden_text() {
  for (const bool hidden : {false, true}) {
    auto xml = source("<Align>BottomLeft</Align>", "2", hidden);
    const auto position = xml.find("</Text2D>");
    xml.insert(position, "<Mirror> 1 </Mirror>");
    const auto tree = output(convert(xml));
    const auto& text = footprint_text(tree);
    const auto& mirror = child(text, "mirror");
    require(mirror.items.size() == 2 && mirror.items[1].value == "1", "镜像必须输出为原生fp_text直属mirror 1");
    require(std::any_of(text.items.begin(), text.items.end(), [](const auto& item) {
      return item.is_atom() && item.value == "hide";
    }) == hidden, "镜像不得改变源文字的隐藏状态");
    require(find(child(text, "effects"), "mirror") == nullptr, "不能用未校准的justify mirror替换直属字段");
    const auto& justify = child(child(text, "effects"), "justify");
    require(justify.items.size() == 3 && justify.items[1].value == "left" && justify.items[2].value == "bottom",
            "镜像不得覆盖源对齐方式");
    xml.replace(xml.find("<Mirror> 1 </Mirror>"), std::string("<Mirror> 1 </Mirror>").size(), "<Mirror>false</Mirror>");
    const auto ordinary = output(convert(xml));
    require(find(footprint_text(ordinary), "mirror") == nullptr, "非镜像文字不应新增mirror标记");
  }
  auto symbol = source("<Align>Center</Align>", "2", false, true);
  symbol.insert(symbol.find("</Text2D>"), "<Mirror>true</Mirror>");
  require(!convert(symbol, true).ok, "封装原生镜像证据不能越界放开符号镜像");
}
void width_family_and_weights() {
  const std::string fields = "<Align>BottomLeft</Align><FontFamily>default</FontFamily><Width>0.1524</Width><Weight>0</Weight>";
  const auto footprint = output(convert(source(fields)));
  const auto& font = child(child(footprint_text(footprint), "effects"), "font");
  number_is(child(font, "size"), 1, 2);
  number_is(child(font, "size"), 2, 0.3048);
  number_is(child(font, "thickness"), 1, 0.15);
  require(!find(font, "face"), "default 内置字体不得输出成外部字体名");
  const auto symbol = output(convert(source(fields, "2", false, true), true));
  // 父级补齐属性在前，直接定位普通图形文字的字体。
  const auto* symbol_text = find(symbol, "text");
  require(symbol_text != nullptr, "GSYM 必须保留源普通文字");
  const auto* symbol_font = find(*symbol_text, "font");
  require(symbol_font != nullptr, "GSYM 必须复用同一字体投影");
  number_is(child(*symbol_font, "size"), 1, 2);
  number_is(child(*symbol_font, "size"), 2, 0.3048);
  const auto ratio = output(convert(source("<FontFamily>default</FontFamily><Weight>0.1</Weight>")));
  number_is(child(child(child(footprint_text(ratio), "effects"), "font"), "thickness"), 1, 0.2);
  const auto external = output(convert(source("<FontFamily>Arial</FontFamily><Italic>true</Italic><Weight>700</Weight><Width>0</Width>")));
  const auto& external_font = child(child(footprint_text(external), "effects"), "font");
  require(child(external_font, "face").items[1].value == "Arial", "外部字体名称须保留");
  require(child(external_font, "italic").items[1].value == "yes" && child(external_font, "bold").items[1].value == "yes",
          "斜体和粗体须保留");
  number_is(child(external_font, "size"), 2, 2);
  const auto normal = output(convert(source("<Weight>400</Weight>")));
  require(!find(child(footprint_text(normal), "effects"), "bold"), "常规字重不能误设粗体");
}
void hidden_stays_independent() {
  const auto tree = output(convert(source("<Align>TopRight</Align><Italic>true</Italic>", "2", true)));
  const auto& text = footprint_text(tree);
  require(std::any_of(text.items.begin(), text.items.end(), [](const auto& item) { return item.is_atom() && item.value == "hide"; }),
          "字体映射不得重置直属 hide");
  const auto& effects = child(text, "effects");
  require(std::none_of(effects.items.begin(), effects.items.end(), [](const auto& item) { return item.is_atom() && item.value == "hide"; }),
          "GFTP 的隐藏状态不能改写为 effects.hide");
}
void source_default_stroke_font() {
  for (const auto* weight : {"0.16666666666666666", "0.2499992062509327", "0.5", "1", "2", "700"}) {
    const auto result = convert(source("<FontFamily>DEFAULT</FontFamily><Weight>" + std::string(weight) + "</Weight>"));
    const auto tree = output(result);
    const auto& font = child(child(footprint_text(tree), "effects"), "font");
    number_is(child(font, "thickness"), 1, 2 * std::stod(weight));
    require(!find(font, "face") && !find(font, "bold"), "DEFAULT必须按默认描边字体投影，不能猜成外部或TrueType字重");
    require(std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
      return d.code == "FOOTPRINT_FONT_SUBSTITUTED" && d.severity == "warning";
    }) == 1, "DEFAULT替代必须恰好告警一次");
  }
  for (const auto* weight : {"-0.1", "nan", "inf", "1e309", "1e-200"}) {
    const auto result = convert(source("<FontFamily>DEFAULT</FontFamily><Weight>" + std::string(weight) + "</Weight>"));
    require(!result.ok && result.artifacts.empty(), "DEFAULT不能绕过数值或线粗精度门禁");
  }
  const auto missing_size = convert(source("<FontFamily>DEFAULT</FontFamily><Weight>0.25</Weight>", ""));
  require(!missing_size.ok && missing_size.artifacts.empty(), "比例字重必须有明确字号");
  const auto underflow = convert(source("<FontFamily>DEFAULT</FontFamily><Weight>1e-200</Weight>", "1e-200", true));
  require(!underflow.ok && underflow.artifacts.empty(), "隐藏文字线粗乘法下溢也必须阻断");
  const auto symbol = convert(source("<FontFamily>DEFAULT</FontFamily><Weight>0.25</Weight>", "2", false, true), true);
  require(!symbol.ok && symbol.artifacts.empty(), "来源封装字体兼容不得扩大到DSYM");
}
void six_place_font_dimensions() {
  const auto tree = output(convert(source("<Width>0.000001</Width>", "2.000001")));
  const auto& size = child(child(child(footprint_text(tree), "effects"), "font"), "size");
  number_is(size, 1, 2.000001);
  number_is(size, 2, 0.000002);
}
void invalid_styles_still_block() {
  for (const auto& xml : {source("<Width>-0.1</Width>"), source("<Width>nan</Width>"),
       source("<Width>0.0000001</Width>"), source("<Weight>0.3</Weight>"), source("<Align>Unknown</Align>"),
       source("<Underline>true</Underline>"), source("", "0"), source("<Width>0.2</Width>", ""),
       source("<Weight>0.1</Weight>", "")}) {
    const auto result = convert(xml);
    require(!result.ok && result.artifacts.empty(), "非法尺寸或未实现字体字段不能悄悄成功");
  }
  const auto fallback = output(convert(source("", "")));
  const auto& size = child(child(child(footprint_text(fallback), "effects"), "font"), "size");
  number_is(size, 1, 1);
  number_is(size, 2, 1);
}
}
int main() {
  try { all_nine_alignments(); native_mirror_preserves_visible_and_hidden_text(); width_family_and_weights();
        hidden_stays_independent(); source_default_stroke_font(); six_place_font_dimensions(); invalid_styles_still_block(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "封装字体共享投影测试通过\n";
  return 0;
}
