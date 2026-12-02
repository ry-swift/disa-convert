#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "../src/disa_standard.hpp"

#include <algorithm>
#include <array>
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
const std::array<std::string, 4> required_fields{"ElectricalType", "Location", "PinLength", "Rotation"};
std::string pin_fields(const std::string& changed = {}, const std::string& value = {}, bool omit = false) {
  std::string result;
  const std::array<std::string, 4> values{"Input", "<X>2</X><Y>-3</Y>", "1", "0"};
  for (std::size_t i = 0; i < required_fields.size(); ++i) {
    if (required_fields[i] == changed && omit) continue;
    result += field(required_fields[i], required_fields[i] == changed ? value : values[i]);
  }
  return result;
}
std::string pin_source(const std::string& fields, bool referenced = true, const std::string& purpose = {}) {
  return "<root xmlns=\"" + std::string(kDisaSymbolPackageXmlNamespace) + "\">"
      "<SymbolAttribute><ID>name</ID><Key>Pin Name</Key><Value>P</Value></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>Pin Number</Key><Value>1</Value></SymbolAttribute>"
      "<Pin><ID>p</ID><PinName>name</PinName><PinNumber>number</PinNumber>" + fields + "</Pin>"
      "<Circle2D><ID>c</ID><CenterPoint><X>0</X><Y>0</Y></CenterPoint><Radius>1</Radius></Circle2D>"
      "<SymbolShape><ID>sh</ID><Shape>c</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>pin-constraints</Name>" + purpose + "<SubPart><Name>1</Name><Shapes>" +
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
std::string prefixed(std::string source) {
  source.replace(source.find("xmlns="), 6, "xmlns:d=");
  for (std::size_t offset = 0; (offset = source.find('<', offset)) != std::string::npos;) {
    offset += source[offset + 1] == '/' ? 2 : 1;
    source.insert(offset, "d:");
    offset += 2;
  }
  return source;
}
void rejects(const std::string& fields, const std::string& code = "INVALID_DISA_GEOMETRY",
             const std::string& missing = {}) {
  for (const bool referenced : {true, false}) {
    const auto plain = pin_source(fields, referenced);
    for (const auto& source : {plain, prefixed(plain)}) {
      const auto result = convert(source);
      require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has_blocking(result.diagnostics, code),
              "源校验必须拒绝活动及未引用非法引脚: " + fields);
      const auto package = parse_disa_symbol_package_xml(source);
      require(has_blocking(package.diagnostics, code) && package.pins.empty(),
              "直接解析必须拒绝活动及未引用非法引脚，不生成默认记录: " + fields);
      if (!missing.empty()) {
        const auto locates = [&](const auto& diagnostics) {
          return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) {
            return d.code == code && d.message.find("对象 p:") != std::string::npos &&
                d.message.find("Pin." + missing) != std::string::npos;
          });
        };
        require(locates(package.diagnostics) && locates(result.diagnostics), "缺失诊断须定位对象ID及字段");
        require(std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& d) {
          return d.code == code && d.path.find("Pin") != std::string::npos;
        }), "缺失诊断须带源路径");
      } else {
        require(!has_blocking(package.diagnostics, "MISSING_REQUIRED_DISA_FIELD") &&
                !has_blocking(result.diagnostics, "MISSING_REQUIRED_DISA_FIELD"), "存在但非法字段不能误报为缺失");
      }
    }
  }
}
void required_pin_fields() {
  for (const auto& name : required_fields) {
    rejects(pin_fields(name, {}, true), "MISSING_REQUIRED_DISA_FIELD", name);
    rejects(pin_fields(name, ""), name == "ElectricalType" ? "INVALID_DISA_ENUM" :
            name == "Location" ? "INVALID_DISA_GEOMETRY" : "INVALID_DISA_NUMBER");
    rejects(pin_fields() + field(name, name == "Location" ? "<X>0</X><Y>0</Y>" :
            name == "ElectricalType" ? "Input" : "0"), "INVALID_DISA_CARDINALITY");
  }
  rejects({}, "MISSING_REQUIRED_DISA_FIELD", "ElectricalType");
  for (const auto& name : required_fields) {
    const auto package = parse_disa_symbol_package_xml(pin_source({}));
    require(std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [&](const auto& d) {
      return d.code == "MISSING_REQUIRED_DISA_FIELD" && d.message.find("Pin." + name) != std::string::npos;
    }), "组合缺失必须逐字段诊断");
  }
  rejects(pin_fields("ElectricalType", "unknown"), "INVALID_DISA_ENUM");
  rejects(pin_fields("Location", "<X>1</X>"));
  rejects(pin_fields("Location", "<Y>1</Y>"));
  rejects(pin_fields("Location", "<X>0</X><Y>0</Y><X>1</X>"), "INVALID_DISA_CARDINALITY");
  for (const auto* value : {"nan", "INF", "1e999", "invalid", ""})
    rejects(pin_fields("Location", field("X", value) + field("Y", "0")), "INVALID_DISA_NUMBER");
}
void explicit_pin_bounds() {
  for (const auto* zero : {"0", "-0"}) {
    const auto source = pin_source(pin_fields("PinLength", zero));
    const auto result = convert(source);
    require(result.ok && result.artifacts.front().content.find("(length 0)") != std::string::npos,
            "零长度连接点必须保留，不能补造正长度");
    require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
      return d.code == "DISA_ZERO_LENGTH_PIN" && d.severity == "warning";
    }), "标准偏差必须告警");
    const auto package = parse_disa_symbol_package_xml(source);
    require(package.pins.size() == 1 && package.pins.front().length == 0 &&
            package.pins.front().at.x == 2 && package.pins.front().at.y == -3 &&
            package.pins.front().electrical_type == "Input", "零长引脚须保留显式位置和电气类型");
    require(std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& d) {
      return d.code == "DISA_ZERO_LENGTH_PIN" && d.severity == "warning";
    }), "直接解析须保留零长度告警");
  }
  rejects(pin_fields("PinLength", "-1"));
  for (const auto* value : {"7", "-7", "6.283185307179587", "-6.283185307179587"})
    rejects(pin_fields("Rotation", value));
  for (const auto* value : {"nan", "INF", "1e999", "invalid"}) {
    rejects(pin_fields("PinLength", value), "INVALID_DISA_NUMBER");
    rejects(pin_fields("Rotation", value), "INVALID_DISA_NUMBER");
  }
}
void valid_endpoints_and_unused_types() {
  for (const auto* rotation : {"0", "6.283185307179586", "-6.283185307179586"}) {
    const auto source = pin_source(pin_fields("Rotation", rotation));
    const auto result = convert(source);
    require(result.ok && result.artifacts.size() == 1 && result.metrics.symbol_count == 1,
            "正长度及合法旋转端点必须转换成功");
    const auto package = parse_disa_symbol_package_xml(source);
    require(package.pins.size() == 1 && std::none_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
      return diagnostic.severity == "blocking";
    }), "直接解析不能拒绝合法旋转端点");
  }
  for (const auto* type : {"Ground", "Terminator"}) {
    const auto source = pin_source(pin_fields("ElectricalType", type), false);
    const auto package = parse_disa_symbol_package_xml(source);
    const auto result = convert(source);
    require(result.ok && !has_blocking_disa_diagnostic(package) && package.pins.empty(),
            "未引用合法类型只校验源合同，不要求目标映射");
    require(std::none_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
      return d.code == "GSYM_GROUND_MAPPED_TO_POWER_IN";
    }), "未引用的 Ground 不应产生转换告警");
    rejects(pin_fields("ElectricalType", type) + field("Rotation", "0"), "INVALID_DISA_CARDINALITY");
  }
}
void ground_pin_scope() {
  const auto visible_ground = pin_fields("ElectricalType", "Ground") + field("PinVisible", "true");
  for (const auto& purpose : {std::string{}, field("Purpose", ""), field("Purpose", "Component")}) {
    const auto result = convert(pin_source(visible_ground, true, purpose));
    require(result.ok && result.artifacts.size() == 1, "普通元件的可见 Ground 必须可导出");
    require(std::count_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
      return d.severity == "warning" && d.code == "GSYM_GROUND_MAPPED_TO_POWER_IN";
    }) == 1, "普通元件的 Ground 应产生一次兼容告警");
  }
  for (const auto& source : {pin_source(pin_fields("ElectricalType", "Ground") + field("PinVisible", "false")),
                            pin_source(visible_ground, true, field("Purpose", "Drawing")),
                            pin_source(pin_fields("ElectricalType", "Terminator"))}) {
    const auto result = convert(source);
    require(!result.ok && result.artifacts.empty() && has_blocking(result.diagnostics, "TARGET_SEMANTICS_UNCONFIRMED"),
            "隐藏 Ground、特殊用途 Ground 和 Terminator 必须阻断");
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
    required_pin_fields();
    explicit_pin_bounds();
    valid_endpoints_and_unused_types();
    ground_pin_scope();
    rotation_limit_is_specific_to_pins();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
