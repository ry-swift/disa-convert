#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace disa_converter;
namespace {
void require(bool value, const std::string& message) {
  if (!value) throw std::runtime_error(message);
}
template <typename Diagnostic>
bool has(const std::vector<Diagnostic>& diagnostics, std::string_view code) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
std::string source_for(bool footprint) {
  if (footprint) {
    std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/standard-smd.dfoo");
    require(bool(file), "缺少标准封装夹具");
    return {std::istreambuf_iterator<char>(file), {}};
  }
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Rectangle><ID>r</ID><Width>2</Width><Height>1</Height></Rectangle>"
      "<SymbolShape><ID>sh</ID><Shape>r</Shape></SymbolShape>"
      "<Symbol><ID>s</ID><Name>corners</Name><SubPart><Name>1</Name><Shapes>sh</Shapes></SubPart></Symbol></root>";
}
std::string variant(std::string source, std::string_view kind, std::string_view x, std::string_view y) {
  std::string fields = "<ChamferX>" + std::string(x) + "</ChamferX><ChamferY>" + std::string(y) + "</ChamferY>";
  for (const auto* corner : {"ChamferUL", "ChamferUR", "ChamferLL", "ChamferLR"})
    fields += "<" + std::string(corner) + ">" + std::string(kind) + "</" + corner + ">";
  source.insert(source.find("</Rectangle>"), fields);
  return source;
}
CliResult convert(const std::string& source, bool footprint) {
  return run_conversion({.input_name = footprint ? "corners.dfoo" : "corners.dsym",
      .input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym"}, source);
}
void blocked(const CliResult& result, std::string_view code) {
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && has(result.diagnostics, code),
          "转换必须明确阻断且没有半成品: " + std::string(code));
}
template <typename Diagnostic>
void unsupported_geometry(const std::vector<Diagnostic>& diagnostics) {
  require(!has(diagnostics, "INVALID_DISA_ENUM") && has(diagnostics, "TARGET_SEMANTICS_UNCONFIRMED"),
          "已知角类型应诊断未支持几何，不应误报非法枚举");
}
void source_variants() {
  for (const bool footprint : {false, true}) {
    const auto source = source_for(footprint);
    const auto baseline = convert(source, footprint);
    require(baseline.ok, "普通矩形应能转换");
    for (const auto* kind : {"0", "1", "Elliptic", "LineSgement", " \t0\n"}) {
      const auto nonzero = variant(source, kind, "0.29", "0.29");
      const auto result = convert(nonzero, footprint);
      unsupported_geometry(result.diagnostics);
      blocked(result, "TARGET_SEMANTICS_UNCONFIRMED");
      if (footprint) unsupported_geometry(parse_disa_footprint_package_xml(nonzero).diagnostics);
      else unsupported_geometry(parse_disa_symbol_package_xml(nonzero).diagnostics);
      const auto zero_source = variant(source, kind, "0", "0");
      const auto zero = convert(zero_source, footprint);
      require(zero.ok && zero.artifacts.size() == 1 &&
          zero.artifacts.front().content == baseline.artifacts.front().content,
          "双零倒角必须与普通矩形等价");
      if (std::string_view(kind) == "0" || std::string_view(kind) == "1")
        require(has(zero.diagnostics, "DISA_LEGACY_COMPATIBILITY"), "数字角类型须披露兼容告警");
      if (footprint) require(!has_blocking_footprint_diagnostic(parse_disa_footprint_package_xml(zero_source)), "独立DFOO解析应接受双零倒角");
      else require(!has_blocking_disa_diagnostic(parse_disa_symbol_package_xml(zero_source)), "独立DSYM解析应接受双零倒角");
      blocked(convert(variant(source, kind, "0", "0.29"), footprint), "TARGET_SEMANTICS_UNCONFIRMED");
    }
    for (const auto* invalid : {"2", "-1", "false", "", "0.0", "Elliptical"})
      blocked(convert(variant(source, invalid, "0", "0"), footprint), "INVALID_DISA_ENUM");
    auto duplicate = variant(source, "0", "0", "0");
    duplicate.insert(duplicate.find("</Rectangle>"), "<ChamferUL>0</ChamferUL>");
    blocked(convert(duplicate, footprint), "INVALID_DISA_CARDINALITY");
    blocked(convert(variant(source, "<Value>0</Value>", "0", "0"), footprint), "INVALID_DISA_SCALAR");
    blocked(convert(variant(source, "0", "nan", "0"), footprint), "INVALID_DISA_NUMBER");
    auto missing = variant(source, "0", "0", "0");
    missing.erase(missing.find("<ChamferY>0</ChamferY>"), std::string("<ChamferY>0</ChamferY>").size());
    blocked(convert(missing, footprint), "TARGET_SEMANTICS_UNCONFIRMED");
    auto mixed = variant(source, "0", "0", "0");
    const std::string upper_right = "<ChamferUR>0</ChamferUR>";
    mixed.replace(mixed.find(upper_right), upper_right.size(), "<ChamferUR>1</ChamferUR>");
    require(convert(mixed, footprint).ok, "四角可独立使用已知类型");
    auto unrelated = source;
    unrelated.insert(unrelated.find(footprint ? "</Footprint>" : "</Symbol>"), "<Purpose>0</Purpose>");
    blocked(convert(unrelated, footprint), "INVALID_DISA_ENUM");
  }
}
}  // namespace
int main() {
  try { source_variants(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
