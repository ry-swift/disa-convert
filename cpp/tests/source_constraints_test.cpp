#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "../src/disa_standard.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
std::string field(const std::string& name, const std::string& value) {
  return "<" + name + ">" + value + "</" + name + ">";
}
std::string pin_source(const std::string& fields, bool referenced = true) {
  return "<root xmlns=\"" + std::string(kDisaSymbolPackageXmlNamespace) + "\">"
      "<SymbolAttribute><ID>name</ID><Key>Pin Name</Key><Value>P</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>"
      "<Pin><ID>p</ID><PinName>name</PinName><PinNumber>number</PinNumber>" + fields + "</Pin>"
      "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<SymbolShape><ID>sh</ID><Shape>c</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>pin-constraints</Name><SubPart><Name>1</Name><Shapes>" +
      (referenced ? "p" : "sh") + "</Shapes></SubPart></Symbol></root>";
}
CliResult convert(const std::string& source) {
  ConversionRequest request{};
  request.input_name = "pin-constraints.dsym";
  request.input_format = "disa-xml-dsym";
  request.source_bytes = source.size();
  return run_conversion(request, source);
}
template <typename Diagnostics>
bool has_blocking(const Diagnostics& diagnostics, const std::string& code) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& diagnostic) {
    return diagnostic.severity == "blocking" && diagnostic.code == code;
  });
}
void rejects(const std::string& fields, const std::string& code = "INVALID_DISA_GEOMETRY") {
  for (const bool referenced : {true, false}) {
    const auto source = pin_source(fields, referenced);
    const auto result = convert(source);
    require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has_blocking(result.diagnostics, code),
            "源校验必须拒绝活动及未引用非法引脚: " + fields);
  }
  const auto package = parse_disa_symbol_package_xml(pin_source(fields));
  require(has_blocking(package.diagnostics, code), "直接解析活动引脚也必须执行同一源约束");
}
void explicit_pin_bounds() {
  for (const auto* zero : {"0", "-0"}) {
    const auto result = convert(pin_source(field("PinLength", zero)));
    require(result.ok && result.artifacts.front().content.find("(length 0)") != std::string::npos,
            "零长度连接点必须保留，不能补造正长度");
    require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
      return d.code == "DISA_ZERO_LENGTH_PIN" && d.severity == "warning";
    }), "标准偏差必须告警");
  }
  rejects(field("PinLength", "-1"));
  for (const auto* value : {"7", "-7", "6.283185307179587", "-6.283185307179587"})
    rejects(field("PinLength", "1") + field("Rotation", value));
  for (const auto* value : {"nan", "INF", "1e999", "invalid"}) {
    rejects(field("PinLength", value), "INVALID_DISA_NUMBER");
    rejects(field("PinLength", "1") + field("Rotation", value), "INVALID_DISA_NUMBER");
  }
}
void endpoints_and_missing_fields_remain_compatible() {
  for (const auto* rotation : {"0", "6.283185307179586", "-6.283185307179586"}) {
    const auto source = pin_source(field("PinLength", "1") + field("Rotation", rotation));
    const auto result = convert(source);
    require(result.ok && result.artifacts.size() == 1 && result.metrics.symbol_count == 1,
            "正长度及合法旋转端点必须转换成功");
    const auto package = parse_disa_symbol_package_xml(source);
    require(package.pins.size() == 1 && std::none_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
      return diagnostic.severity == "blocking";
    }), "直接解析不能拒绝合法旋转端点");
  }
  for (const auto& fields : {std::string{}, field("PinLength", "1"), field("Rotation", "0")}) {
    const auto result = convert(pin_source(fields));
    require(result.ok && result.metrics.symbol_count == 1 &&
            parse_disa_symbol_package_xml(pin_source(fields)).pins.size() == 1,
            "缺省引脚字段必须保留已有兼容行为");
  }
}
void rotation_limit_is_specific_to_pins() {
  const auto source = "<root><Rectangle><ID>r</ID><Width>2</Width><Height>1</Height>"
      "<Rotation>7</Rotation></Rectangle></root>";
  const auto document = detail::parse_disa_xml_document(source);
  const auto rectangle = detail::disa_xml_children(document, *document.root_index, "Rectangle").front();
  const auto diagnostics = detail::validate_standard_object(document, rectangle, false);
  require(std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  }), "Pin旋转边界不能扩大到其它对象的Rotation字段");
}
}  // namespace

int main() {
  try {
    explicit_pin_bounds();
    endpoints_and_missing_fields_remain_compatible();
    rotation_limit_is_specific_to_pins();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
