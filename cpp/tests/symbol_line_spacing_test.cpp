#include "disa_converter/converter.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/disa.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
void require(bool value, const char* message) {
  if (!value) throw std::runtime_error(message);
}
std::string source(std::string spacing, std::string text = "TEXT", std::string property = "PROPERTY",
                   std::string name = "NAME", std::string number = "1", std::string character = "0") {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<FontDefinition><ID>f</ID><FontFamily>Arial</FontFamily><Weight>0</Weight><CharSpace>" + character +
      "</CharSpace><LineSpace>" + spacing + "</LineSpace></FontDefinition>"
      "<Text2D><ID>t</ID><FontDefinition>f</FontDefinition><FontSize>2</FontSize><Text>" + text +
      "</Text><OriginPoint><X>1</X><Y>2</Y></OriginPoint></Text2D>"
      "<SymbolText><ID>g</ID><Text>t</Text></SymbolText>"
      "<SymbolAttribute><ID>a</ID><Key>Note</Key><Value>" + property + "</Value><Text>t</Text></SymbolAttribute>"
      "<SymbolAttribute><ID>n</ID><Key>PinName</Key><Value>" + name + "</Value><Text>t</Text></SymbolAttribute>"
      "<SymbolAttribute><ID>v</ID><Key>PinNumber</Key><Value>" + number + "</Value><Text>t</Text></SymbolAttribute>"
      "<Pin><ID>p</ID><PinName>n</PinName><PinNumber>v</PinNumber><PinLength>1</PinLength>"
      "<ElectricalType>Passive</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>"
      "<Symbol><ID>s</ID><Name>spacing</Name><SubPart><Name>1</Name><Shapes>g</Shapes><Shapes>a</Shapes>"
      "<Shapes>p</Shapes></SubPart></Symbol></root>";
}
CliResult convert(const std::string& xml) {
  ConversionRequest request{};
  request.input_name = "spacing.dsym";
  request.input_format = "disa-xml-dsym";
  return run_conversion(request, xml);
}
void refused(const std::string& xml, std::string_view code = "TARGET_SEMANTICS_UNCONFIRMED") {
  const auto parsed = parse_disa_symbol_package_xml(xml);
  require(has_blocking_disa_diagnostic(parsed), "直接解析不能漏过不支持的行距");
  const auto result = convert(xml);
  require(!result.ok && result.artifacts.empty(), "不支持的文字不得发布目标产物");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& diagnostic) {
    return diagnostic.severity == "blocking" && diagnostic.code == code;
  }), "应保留明确的源错误或目标表达缺口诊断");
}
void single_line() {
  const auto native_only = [](const std::string& content) {
    auto document = parse_s_expr_document(content);
    for (auto& symbol : document.expressions.front().items) {
      if (!symbol.is_list() || symbol.items.empty() || symbol.items.front().value != "symbol") continue;
      symbol.items.erase(std::remove_if(symbol.items.begin(), symbol.items.end(), [](const auto& item) {
        return item.is_list() && item.items.size() >= 3 && item.items[0].value == "property" &&
            item.items[1].value.find("DISA.Semantics/") == 0;
      }), symbol.items.end());
    }
    return print_s_expr_document(document);
  };
  const auto baseline = convert(source("0"));
  require(baseline.ok, "零行距基线应成功");
  for (const auto* spacing : {"0", ".25", "1", "2", "1e300"}) {
    const auto xml = source(spacing);
    const auto parsed = parse_disa_symbol_package_xml(xml);
    require(!has_blocking_disa_diagnostic(parsed), "直接解析应接受单行有限非负行距");
    require(parsed.font_definitions.size() == 1 && parsed.font_definitions[0].line_space == std::stod(spacing),
            "兼容不能把源行距改写为零");
    const auto result = convert(xml);
    require(result.ok && result.artifacts.size() == 1, "单行行距不能阻断转换");
    require(native_only(result.artifacts[0].content) == native_only(baseline.artifacts[0].content),
            "单行行距不得改变原生文字几何、属性或引脚");
  }
  require(convert(source("0", "FIRST&#10;SECOND")).ok, "已有零行距行为应保持");
}
void all_consumers() {
  for (const auto* separator : {"&#10;", "&#13;", "&#x85;", "&#x2028;", "&#x2029;"}) {
    const auto multiple = std::string("FIRST") + separator + "SECOND";
    refused(source(".25", multiple));
    refused(source(".25", "TEXT", multiple));
    refused(source(".25", "TEXT", "PROPERTY", multiple));
    refused(source(".25", "TEXT", "PROPERTY", "NAME", multiple));
  }
  auto shared = source("2");
  shared.insert(shared.find("</root>"),
      "<Text2D><ID>t2</ID><FontDefinition>f</FontDefinition><FontSize>1</FontSize>"
      "<Text>FIRST&#10;SECOND</Text></Text2D><SymbolText><ID>g2</ID><Text>t2</Text></SymbolText>");
  shared.insert(shared.find("</SubPart>"), "<Shapes>g2</Shapes>");
  refused(shared);
  // 未引用对象继续只做源合法性检查，不能因其它文字复用字体而扩大投影范围。
  shared.erase(shared.find("<Shapes>g2</Shapes>"), std::string("<Shapes>g2</Shapes>").size());
  require(convert(shared).ok, "未活动多行文字不应改变原有校验范围");
}
void unchanged_boundaries() {
  refused(source("-.25"));
  refused(source("1", "TEXT", "PROPERTY", "NAME", "1", ".2"));
  for (const auto* spacing : {"NaN", "INF", "-INF", "1e999"}) refused(source(spacing), "INVALID_DISA_NUMBER");
  for (const auto* separator : {"&#11;", "&#12;"}) {
    const auto result = convert(source("1", std::string("A") + separator + "B"));
    require(!result.ok && result.artifacts.empty(), "XML 禁止控制字符不能经单行兼容放行");
  }
}
}  // namespace

int main() {
  try { single_line(); all_consumers(); unchanged_boundaries(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "符号单行行距与消费者边界测试通过\n";
}
