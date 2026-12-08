#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
std::string xml(const std::string& body) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + body + "</root>";
}
CliResult convert(const std::string& body) {
  ConversionRequest request{};
  request.input_name = "scope.dsym";
  request.input_format = "disa-xml-dsym";
  return run_conversion(request, xml(body));
}
void refused(const CliResult& result) {
  require(!result.ok && result.artifacts.empty(), "不能丢失或去重属性后成功");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.code == "TARGET_SEMANTICS_UNCONFIRMED";
  }), "须明确报告目标表达缺口");
}
void attribute_scope() {
  const std::string attributes =
      "<SymbolAttribute><ID>a</ID><Key>SymbolName</Key><Value>ABC</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>";
  const std::string pin =
      "<Pin><ID>p</ID><ElectricalType>Input</ElectricalType><PinName>a</PinName>"
      "<PinNumber>number</PinNumber><Location><X>0</X><Y>0</Y></Location>"
      "<PinLength>0</PinLength><Rotation>0</Rotation></Pin>";
  const std::string first =
      "<Symbol><ID>one</ID><Name>First</Name><SubPart><Name>A</Name><Shapes>a</Shapes></SubPart></Symbol>";
  const std::string second =
      "<Symbol><ID>two</ID><Name>Second</Name><SubPart><Name>A</Name><Shapes>p</Shapes></SubPart></Symbol>";
  const auto body = attributes + pin + first + second;
  const auto result = convert(body);
  require(result.ok && result.artifacts.size() == 1, "跨符号共享属性引用应保持隔离");
  const auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(xml(body)));
  const auto& owner = library.symbols.at(0);
  const auto& pin_owner = library.symbols.at(1);
  require(owner.properties.at(1).value == "ABC" && pin_owner.properties.at(1).value == "Second" &&
          owner.units.front().properties.at(0).value == "ABC" && pin_owner.units.front().pins.at(0).name == "ABC",
          "共享 SymbolName 应分别用于首个符号的 Value 和静态文字，以及另一个符号的引脚名称");
  refused(convert(attributes + pin +
      "<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>A</Name><Shapes>a</Shapes><Shapes>p</Shapes>"
      "</SubPart></Symbol>"));
  refused(convert(attributes +
      "<SymbolAttribute><ID>b</ID><Key>SymbolName</Key><Value>DEF</Value></SymbolAttribute>"
      "<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>A</Name><Shapes>a</Shapes><Shapes>b</Shapes>"
      "</SubPart></Symbol>"));
  const std::string implicit = "<Symbol><ID>s</ID><Name>x</Name></Symbol>";
  for (const std::string key : {"Reference", "Value"}) {
    const auto field = "<Key>" + key + "</Key><Value>one</Value></SymbolAttribute>";
    refused(convert("<SymbolAttribute><ID>first</ID>" + field + "<SymbolAttribute><ID>second</ID>" + field + implicit));
  }
  require(convert(attributes + pin + "<SymbolAttribute><ID>b</ID><Key>SymbolName</Key><Value>DEF</Value>"
      "</SymbolAttribute>" + implicit).ok, "隐式子件的引脚名称与符号属性同键时应分别保留");
}
}
int main() {
  try { attribute_scope(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
