#include "disa_converter/disa.hpp"
#include "../src/disa_symbol_common.hpp"

#include <iostream>
#include <stdexcept>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) { if (!condition) throw std::runtime_error(message); }

void names() {
  struct Case { std::string source, target, diagnostic; };
  for (const auto& item : std::vector<Case>{
      {"~A1~/CS", "~{A1}/CS", "PIN_NAME_OVERLINE_COMPATIBILITY"},
      {"A5/~RST~", "A5/~{RST}", "PIN_NAME_OVERLINE_COMPATIBILITY"},
      {"~A~B/~C~", "~{A}B/~{C}", "PIN_NAME_OVERLINE_COMPATIBILITY"},
      {"~A~~B~", "~{A}~{B}", "PIN_NAME_OVERLINE_COMPATIBILITY"},
      {"", "", ""}, {"普通名称", "普通名称", ""},
      {"~{A1}/CS", "~{A1}/CS", ""}, {"~{A_{1}}", "~{A_{1}}", ""},
      {"~{A~{B}}", "~{A~{B}}", ""},
      {"~A~B~", "~A~B~", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~~", "~~", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~{A}/~B~", "~{A}/~B~", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~{A~B~}", "~{A~B~}", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~{A", "~{A", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~{}", "~{}", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~{A}}", "~{A}}", "PIN_NAME_OVERLINE_UNPARSED"},
      {"~A{B}~", "~A{B}~", "PIN_NAME_OVERLINE_UNPARSED"}}) {
    std::vector<DisaDiagnostic> diagnostics;
    const auto actual = detail::project_disa_pin_name(item.source, &diagnostics, "$.Pin.p.PinName");
    require(actual == item.target, "引脚名必须整串规范化或完整保留");
    require(diagnostics.size() == (item.diagnostic.empty() ? 0U : 1U), "诊断数量错误");
    if (!diagnostics.empty())
      require(diagnostics[0].code == item.diagnostic && diagnostics[0].severity == "warning" &&
              diagnostics[0].path == "$.Pin.p.PinName", "兼容诊断应准确绑定引脚名");
    require(detail::project_disa_pin_name(actual) == actual, "重复投影不能重复包装");
  }
}

void source_preserved() {
  const auto package = parse_disa_symbol_package_xml(
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<SymbolAttribute><ID>n</ID><Key>Pin Name</Key><Value>~A1~/CS</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>num</ID><Key>Pin Number</Key><Value>~NUMBER~</Value></SymbolAttribute>"
      "<Pin><ID>p</ID><PinName>n</PinName><PinNumber>num</PinNumber><PinLength>1</PinLength>"
      "<ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>"
      "<Symbol><ID>s</ID><Name>overline</Name><SubPart><Name>1</Name><Shapes>p</Shapes></SubPart></Symbol></root>");
  require(!has_blocking_disa_diagnostic(package), "合法局部标记不应阻断解析");
  require(package.pins.at(0).name == "~A1~/CS" && package.attributes.at(0).value == "~A1~/CS",
          "解析源记录不能被目标语法改写");
  const auto library = to_symbol_library_ir(package);
  const auto& pin = library.symbols.at(0).units.at(0).pins.at(0);
  require(pin.name == "~{A1}/CS" && pin.number == "~NUMBER~", "仅目标引脚名允许规范化");
  require(pin.name_source_id == "n" && pin.number_source_id == "num", "源属性引用不能改变");
  require(package.pins.at(0).name == "~A1~/CS", "IR 投影不得回写源记录");
}
}

int main() {
  try { names(); source_preserved(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  std::cout << "引脚名局部上划线测试通过\n";
}
