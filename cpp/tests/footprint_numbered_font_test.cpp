#include "disa_converter/converter.hpp"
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
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
bool headed(const SExprNode& node, std::string_view name) {
  return node.is_list() && !node.items.empty() && node.items.front().value == name;
}
std::vector<const SExprNode*> children(const SExprNode& node, std::string_view name) {
  std::vector<const SExprNode*> result;
  for (const auto& item : node.items) if (headed(item, name)) result.push_back(&item);
  return result;
}
const SExprNode& child(const SExprNode& node, std::string_view name) {
  const auto found = children(node, name);
  require(found.size() == 1, "目标字段必须唯一存在");
  return *found.front();
}
void number(const SExprNode& node, std::size_t index, double expected) {
  require(std::abs(std::stod(node.items.at(index).value) - expected) <= 0.00000051,
          "文字块数值与源比例不一致");
}
std::string fields(std::string family = "3", std::string weight = "0.25",
                   std::string character = "0.25", std::string line = "1.25") {
  return "<FontFamily>" + family + "</FontFamily><Weight>" + weight +
      "</Weight><Width>0.7</Width><CharSpace>" + character + "</CharSpace><LineSpace>" + line + "</LineSpace>";
}
std::string source(const std::string& font, std::string size = "2", bool hidden = false,
                   bool symbol = false, std::string value = "TEXT", std::string extra = "") {
  const auto text = "<Text2D><ID>t</ID><FontDefinition>f</FontDefinition>" +
      (size.empty() ? "" : "<FontSize>" + size + "</FontSize>") +
      "<Text>" + value + "</Text><OriginPoint><X>1</X><Y>2</Y></OriginPoint>" + extra + "</Text2D>";
  const auto shape = symbol ? "<SymbolText><ID>st</ID><Text>t</Text></SymbolText>"
      "<Symbol><ID>s</ID><Name>numbered</Name><SubPart><Name>1</Name><Shapes>st</Shapes></SubPart></Symbol>" :
      "<FootprintAttribute><ID>st</ID><Text>t</Text><Key>Note</Key><Value>" + value +
      "</Value><Layer>TopSilkscreenLayer</Layer><KeyVisible>false</KeyVisible><ValueVisible>" +
      (hidden ? "false" : "true") + "</ValueVisible></FootprintAttribute>"
      "<Footprint><ID>s</ID><Name>numbered</Name><Shapes>st</Shapes></Footprint>";
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<FontDefinition><ID>f</ID>" + font + "</FontDefinition>" + text + shape + "</root>";
}
CliResult convert(const std::string& xml, bool symbol = false) {
  ConversionRequest request{};
  request.input_name = symbol ? "font.dsym" : "font.dfoo";
  request.input_format = symbol ? "disa-xml-dsym" : "disa-xml-dfoo";
  return run_conversion(request, xml);
}
SExprNode output(const CliResult& result) {
  if (!result.ok || result.artifacts.size() != 1) {
    std::string details;
    for (const auto& d : result.diagnostics) details += d.code + ": " + d.message + '\n';
    throw std::runtime_error(details);
  }
  return parse_s_expr_document(result.artifacts.front().content).expressions.front();
}
const SExprNode& text(const SExprNode& tree) {
  for (const auto* node : children(tree, "fp_text"))
    if (node->items.size() > 2 && node->items[1].value == "user") return *node;
  throw std::runtime_error("缺少源文字");
}
std::size_t diagnostics(const CliResult& result, std::string_view code) {
  return static_cast<std::size_t>(std::count_if(result.diagnostics.begin(), result.diagnostics.end(),
      [&](const auto& d) { return d.code == code; }));
}
void supported_numeric_families_and_weights() {
  for (const auto* family : {"1", "2", "3", "4", "6", "003"}) {
    for (const auto* weight : {"0.1", "0.125", "0.15748", "0.25"}) {
      const auto result = convert(source(fields(family, weight)));
      const auto tree = output(result);
      require(diagnostics(result, "FOOTPRINT_FONT_SUBSTITUTED") == 1 &&
              diagnostics(result, "FOOTPRINT_TEXT_SPACING_UNVERIFIED") == 1,
              "每个活动字体必须各报告一次替代及间距告警");
      const auto& native = text(tree);
      const auto& font = child(child(native, "effects"), "font");
      const auto& block = child(child(tree, "textblksettings"), "textsetupsetting");
      require(children(font, "face").empty(), "数字字体编号不能输出为外部字体名");
      number(child(native, "textblk"), 1, 1);
      number(child(block, "textblk"), 1, 1);
      number(child(block, "textname"), 1, -1);
      number(child(block, "textheight"), 1, 2);
      number(child(block, "textwidth"), 1, 1.4);
      number(child(block, "textphotowidth"), 1, 2 * std::stod(weight));
      number(child(font, "thickness"), 1, 2 * std::stod(weight));
      number(child(block, "textcharspace"), 1, 0.5);
      number(child(block, "textlinespace"), 1, 2.5);
      number(child(font, "line_spacing"), 1, 2500000);
    }
  }
  for (const auto* weight : {"0", "400", "700"}) {
    const auto result = convert(source(fields("1", weight, "0", "0")));
    const auto tree = output(result);
    const auto& font = child(child(text(tree), "effects"), "font");
    number(child(font, "thickness"), 1, 0.15);
    require(children(font, "bold").empty() == (std::string(weight) != "700"), "既有常规和粗体行为改变");
    require(diagnostics(result, "FOOTPRINT_TEXT_SPACING_UNVERIFIED") == 0, "中性间距不应产生未验证告警");
  }
  const auto defaults = output(convert(source("<FontFamily>1</FontFamily><Weight>0</Weight><Width>0</Width>")));
  const auto& default_block = child(child(defaults, "textblksettings"), "textsetupsetting");
  number(child(default_block, "textwidth"), 1, 2);
  number(child(default_block, "textcharspace"), 1, 0);
  number(child(default_block, "textlinespace"), 1, 0);
}
void layout_and_hidden_states() {
  const std::array<const char*, 9> aligns{"Center", "CenterLeft", "CenterRight", "TopLeft", "TopCenter",
                                        "TopRight", "BottomLeft", "BottomCenter", "BottomRight"};
  for (const std::string align : aligns) for (const bool hidden : {false, true}) {
    const auto tree = output(convert(source(fields() + "<Align>" + align + "</Align><Italic>true</Italic>",
        "2", hidden, false, "TEXT", "<Mirror>true</Mirror><Rotation>1.5707963267948966</Rotation>")));
    const auto& native = text(tree);
    const auto& effects = child(native, "effects");
    const auto justifications = children(effects, "justify");
    std::vector<std::string> expected;
    for (const auto* side : {"Left", "Right", "Top", "Bottom"}) {
      if (align.find(side) != std::string::npos) {
        std::string value = side;
        value[0] = static_cast<char>(value[0] + ('a' - 'A'));
        expected.push_back(std::move(value));
      }
    }
    require((justifications.empty() ? 0 : justifications.front()->items.size() - 1) == expected.size(),
            "字体兼容不能改变九宫格对齐");
    for (std::size_t i = 0; i < expected.size(); ++i)
      require(justifications.front()->items[i + 1].value == expected[i], "对齐方向错误");
    number(child(native, "at"), 1, 1);
    number(child(native, "at"), 2, -2);
    number(child(native, "at"), 3, 90);
    number(child(native, "mirror"), 1, 1);
    require(std::any_of(native.items.begin(), native.items.end(), [](const auto& n) {
      return n.is_atom() && n.value == "hide";
    }) == hidden, "数字字体不能改变隐藏状态");
    require(child(child(effects, "font"), "italic").items[1].value == "yes", "斜体丢失");
  }
  const auto zero = output(convert(source(fields(), "0", true)));
  number(child(child(child(zero, "textblksettings"), "textsetupsetting"), "textheight"), 1, 0);
}
void invalid_inputs_and_symbol_isolation() {
  std::vector<std::string> invalid;
  for (const auto* family : {"0", "000", "-1", "+1", "1.0", "Arial", "２"})
    invalid.push_back(source(fields(family)));
  for (const auto* weight : {"-0.1", "1", "523", "nan", "inf"})
    invalid.push_back(source(fields("1", weight)));
  for (const auto* value : {"-0.1", "nan", "inf", "1e309", "0.00000001"}) {
    invalid.push_back(source(fields("1", "0.1", value)));
    invalid.push_back(source(fields("1", "0.1", "0.25", value)));
  }
  invalid.push_back(source(fields("1", "0.1", "0.25", "1e100")));
  invalid.push_back(source(fields(), ""));
  invalid.push_back(source("<FontFamily>1</FontFamily><Weight>0</Weight>", ""));
  invalid.push_back(source(fields(), "0"));
  invalid.push_back(source(fields(), "0.0000001"));
  invalid.push_back(source(fields("1", "0.1", "0.00000001", "0"), "2", true));
  const auto underflow = convert(source(fields("1", "0.1", "1e-200", "0"), "1e-200", true));
  require(!underflow.ok && underflow.artifacts.empty() && diagnostics(underflow, "TARGET_PRECISION_LIMIT") == 1,
          "隐藏文字的非零字距也不得在乘法下溢后作为零输出");
  invalid.push_back(source(fields() + "<Underline>true</Underline>"));
  invalid.push_back(source(fields(), "2", false, false, "A&#10;B"));
  for (const auto& xml : invalid) {
    const auto result = convert(xml);
    require(!result.ok && result.artifacts.empty(), "未支持或无效字体不能悄悄发布产物");
  }
  for (const auto* weight : {"0.1", "0.25"}) {
    const auto result = convert(source(fields("1", weight), "2", false, true), true);
    require(!result.ok && result.artifacts.empty(), "DFOO 数字字体兼容不能放宽 GSYM");
  }
  output(convert(source(fields("1", "0.1", "0.25", "0"), "2", false, false, "A&#10;B")));
  const auto ordinary = output(convert(source(fields("Arial", "700", "0", "0"))));
  require(children(ordinary, "textblksettings").empty(), "普通字体不能新增数字字体文字块");
  require(child(child(child(text(ordinary), "effects"), "font"), "face").items[1].value == "Arial",
          "普通命名字体行为改变");
}
}  // namespace

int main() {
  try { supported_numeric_families_and_weights(); layout_and_hidden_states(); invalid_inputs_and_symbol_isolation(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "封装数字字体兼容测试通过\n";
  return 0;
}
