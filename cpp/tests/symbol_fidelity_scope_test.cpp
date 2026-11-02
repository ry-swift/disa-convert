#include "disa_converter/converter.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
CliResult convert(const std::string& body) {
  ConversionRequest request{};
  request.input_name = "scope.dsym";
  request.input_format = "disa-xml-dsym";
  return run_conversion(request,
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">" + body + "</root>");
}
void refused(const CliResult& result) {
  require(!result.ok && result.artifacts.empty(), "不能丢失或去重属性后成功");
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.code == "TARGET_SEMANTICS_UNCONFIRMED";
  }), "须明确报告目标表达缺口");
}
void attribute_scope() {
  const std::string attributes =
      "<SymbolAttribute><ID>a</ID><Key>Owned</Key><Value>ABC</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>";
  const std::string pin =
      "<Pin><ID>p</ID><ElectricalType>Input</ElectricalType><PinName>a</PinName>"
      "<PinNumber>number</PinNumber><Location><X>0</X><Y>0</Y></Location>"
      "<PinLength>0</PinLength><Rotation>0</Rotation></Pin>";
  const std::string first =
      "<Symbol><ID>one</ID><Name>First</Name><SubPart><Name>A</Name><Shapes>a</Shapes></SubPart></Symbol>";
  const std::string second =
      "<Symbol><ID>two</ID><Name>Second</Name><SubPart><Name>A</Name><Shapes>p</Shapes></SubPart></Symbol>";
  const auto result = convert(attributes + pin + first + second);
  require(result.ok && result.artifacts.size() == 1, "跨符号共享属性引用应保持隔离");
  require(result.artifacts.front().content.find("\"Owned\"") != std::string::npos,
          "别的符号的引脚不得吞掉当前符号属性");
  refused(convert(attributes + pin +
      "<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>A</Name><Shapes>a</Shapes><Shapes>p</Shapes>"
      "</SubPart></Symbol>"));
  refused(convert(attributes +
      "<SymbolAttribute><ID>b</ID><Key>Owned</Key><Value>DEF</Value></SymbolAttribute>"
      "<Symbol><ID>s</ID><Name>x</Name><SubPart><Name>A</Name><Shapes>a</Shapes><Shapes>b</Shapes>"
      "</SubPart></Symbol>"));
}
}
int main() {
  try { attribute_scope(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
