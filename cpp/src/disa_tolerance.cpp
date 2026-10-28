#include "disa_tolerance.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace disa_converter::detail {
namespace {
constexpr std::array<std::string_view, 5> kToleranceTypes{
    "DistanceTolerance", "AngleTolerance", "OffsetTolerance", "IntersectionTolerance", "UserDefined"};

std::string trim(std::string value) {
  const auto first = value.find_first_not_of(" \t\r\n");
  if (first == value.npos) return {};
  return value.substr(first, value.find_last_not_of(" \t\r\n") - first + 1);
}

std::optional<bool> boolean(const DisaXmlDocument& doc, std::size_t node,
                            std::span<const std::string> names = {}) {
  const auto text = trim(disa_xml_text(doc, node, "IsZero", names).value_or(""));
  if (text == "true" || text == "1") return true;
  if (text == "false" || text == "0") return false;
  return std::nullopt;
}
}  // namespace

std::vector<DisaXmlDiagnostic> validate_disa_tolerances(
    const DisaXmlDocument& doc, std::size_t node, std::span<const std::string> names) {
  std::vector<DisaXmlDiagnostic> out;
  if (node >= doc.nodes.size()) {
    out.push_back({"blocking", "INVALID_DISA_CARDINALITY", "容差所属对象不存在", "$"});
    return out;
  }
  for (const auto declaration : disa_xml_children(doc, node, "Tolerance", names)) {
    const auto fail = [&](std::string code, std::string message, std::string path) {
      out.push_back({"blocking", std::move(code), std::move(message), std::move(path)});
    };
    for (const auto field : {"IsZero", "LimitsValue", "ToleranceType"}) {
      const auto values = disa_xml_children(doc, declaration, field, names);
      const auto path = values.empty() ? doc.nodes[declaration].path + "." + field : doc.nodes[values.front()].path;
      if (values.size() != 1) {
        fail("INVALID_DISA_CARDINALITY", std::string("每条容差必须恰好声明一个 ") + field, path);
        continue;
      }
      const auto value_node = values.front();
      const bool nested = std::any_of(doc.nodes[value_node].children.begin(), doc.nodes[value_node].children.end(),
          [&](const auto child) { return doc.nodes[child].type == DisaXmlNodeType::Element; });
      if (nested) {
        fail("INVALID_DISA_SCALAR", "容差标量不能包含子对象", path);
        continue;
      }
      if (std::string_view(field) == "IsZero" && !boolean(doc, declaration, names))
        fail("INVALID_DISA_BOOLEAN", "容差 IsZero 必须为 true、false、1 或 0", path);
      else if (std::string_view(field) == "LimitsValue") {
        const auto number = disa_xml_number(doc, declaration, field, names);
        // .11 A.2.5 表 A.6 未对 LimitsValue 规定正负范围，不能添加制造公差约束。
        if (!number || !std::isfinite(*number))
          fail("INVALID_DISA_NUMBER", "容差 LimitsValue 必须为有限数值", path);
      } else if (std::string_view(field) == "ToleranceType") {
        const auto value = trim(disa_xml_text(doc, declaration, field, names).value_or(""));
        if (std::find(kToleranceTypes.begin(), kToleranceTypes.end(), value) == kToleranceTypes.end())
          fail("INVALID_DISA_ENUM", "容差 ToleranceType 不属于标准五种类型", path);
      }
    }
  }
  return out;
}

std::vector<GeometryTolerance> read_disa_tolerances(const DisaXmlDocument& doc, std::size_t node) {
  if (!validate_disa_tolerances(doc, node).empty())
    throw std::invalid_argument("容差声明未通过源约束校验，不能生成默认值代替原数据");
  std::vector<GeometryTolerance> values;
  for (const auto declaration : disa_xml_children(doc, node, "Tolerance"))
    values.push_back({.type = trim(disa_xml_text(doc, declaration, "ToleranceType").value()),
                      .is_zero = boolean(doc, declaration).value(),
                      .limit = disa_xml_number(doc, declaration, "LimitsValue").value()});
  return values;
}
}  // namespace disa_converter::detail
