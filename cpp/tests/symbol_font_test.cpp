#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }
std::string font_source(std::string weight = "0.1", std::string family = "default", std::string size = "2") {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<FontDefinition><ID>font</ID><FontFamily>" + family + "</FontFamily><Weight>" + weight + "</Weight></FontDefinition>"
      "<Text2D><ID>text</ID><FontDefinition>font</FontDefinition>" +
      (size.empty() ? "" : "<FontSize>" + size + "</FontSize>") +
      "<OriginPoint><X>1</X><Y>2</Y></OriginPoint><Text>TEXT</Text></Text2D>"
      "<SymbolText><ID>graphic</ID><Text>text</Text></SymbolText>"
      "<SymbolAttribute><ID>property</ID><Key>Note</Key><Value>PROPERTY</Value><Text>text</Text></SymbolAttribute>"
      "<SymbolAttribute><ID>name</ID><Key>PinName</Key><Value>NAME</Value><Text>text</Text></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>PinNumber</Key><Value>1</Value></SymbolAttribute>"
      "<Pin><ID>pin</ID><PinName>name</PinName><PinNumber>number</PinNumber><PinLength>1</PinLength>"
      "<ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>"
      "<Symbol><ID>symbol</ID><Name>font</Name><SubPart><Name>1</Name><Shapes>graphic</Shapes>"
      "<Shapes>property</Shapes><Shapes>pin</Shapes></SubPart></Symbol></root>";
}
CliResult convert(const std::string& source) {
  ConversionRequest request{};
  request.input_name = "font.dsym";
  request.input_format = "disa-xml-dsym";
  return run_conversion(request, source);
}
bool diagnosed(const CliResult& result, std::string_view code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
const SExprNode* find(const SExprNode& node, std::string_view head, std::string_view value = {}) {
  if (!node.is_list()) return nullptr;
  if (!node.items.empty() && node.items[0].value == head &&
      (value.empty() || (node.items.size() > 1 && node.items[1].value == value))) return &node;
  for (const auto& child : node.items) if (const auto* found = find(child, head, value)) return found;
  return nullptr;
}
void require_thickness(const SExprNode* node, double expected) {
  require(node != nullptr, "缺少目标文字或属性节点");
  const auto* thickness = find(*node, "thickness");
  require(thickness != nullptr && thickness->items.size() == 2 &&
          std::abs(std::stod(thickness->items[1].value) - expected) < 1e-12,
          "比例字重必须按字体大小转换为毫米线粗");
}
void stroke_weights() {
  const auto result = convert(font_source());
  require(result.ok && result.artifacts.size() == 1, "内建描边字体比例字重应可转换");
  const auto tree = parse_s_expr_document(result.artifacts[0].content);
  const auto& root = tree.expressions.front();
  require_thickness(find(root, "property", "Note"), 0.2);
  require_thickness(find(root, "text", "TEXT"), 0.2);
  require_thickness(find(root, "name", "NAME"), 0.2);
  require(find(root, "text", "NAME") == nullptr, "引脚名称不得另存为独立文本");
  require(find(root, "face", "default") == nullptr, "内建默认字体不能作为缺失的 TrueType 字体名输出");
  const auto historical = convert(font_source("0.00983234", "default", "1.5"));
  require(historical.ok, "真实样本的小比例字重不应继续阻断");
  const auto historical_tree = parse_s_expr_document(historical.artifacts[0].content);
  require_thickness(find(historical_tree.expressions[0], "property", "Note"), 0.014749);
  const auto fine = convert(font_source("0.1", "default", "0.00001"));
  require(fine.ok, "六位可表达的字体线粗不能沿用四位精度误拒绝");
  const auto fine_tree = parse_s_expr_document(fine.artifacts[0].content);
  require_thickness(find(fine_tree.expressions[0], "property", "Note"), 0.000001);
  const auto builtin = convert(font_source("0.2", "", "1"));
  require(builtin.ok, "空字体名的内建描边字体同样使用比例线粗");
}
void unsupported_weights() {
  for (const auto& source : {font_source("0.3"), font_source("-0.1"), font_source("0.1", "UnknownFont")}) {
    const auto result = convert(source);
    require(!result.ok && result.artifacts.empty() && diagnosed(result, "TARGET_SEMANTICS_UNCONFIRMED"),
            "未知字体或未定义比例不能悄悄近似");
  }
  const auto absent = convert(font_source("0.1", "default", ""));
  require(!absent.ok && diagnosed(absent, "INVALID_DISA_GEOMETRY"), "缺少字高时无法解释比例字重");
  const auto tiny = convert(font_source("0.1", "default", "0.000001"));
  require(!tiny.ok && diagnosed(tiny, "TARGET_PRECISION_LIMIT"), "线粗舍入为零必须明确阻断");
  const auto zero = convert(font_source("0"));
  require(zero.ok && zero.artifacts[0].content.find("thickness") == std::string::npos,
          "历史零字重继续使用默认线粗");
  const auto true_type = convert(font_source("700", "Arial"));
  require(true_type.ok && true_type.artifacts[0].content.find("thickness") == std::string::npos,
          "TrueType 字重不能错误解释成毫米线粗");
}
}
int main() {
  try { stroke_weights(); unsupported_weights(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "符号描边字体线粗测试通过\n";
  return 0;
}
