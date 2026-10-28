#include "../src/disa_standard.hpp"
#include "../src/disa_tolerance.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
using namespace disa_converter;
using namespace disa_converter::detail;

void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}

DisaXmlDocument document(std::string fields, std::string owner = "Symbol") {
  return parse_disa_xml_document("<root><" + owner + "><ID>x</ID>" + fields + "</" + owner + "></root>");
}

std::size_t owner(const DisaXmlDocument& doc, std::string_view type = "Symbol") {
  require(doc.root_index.has_value() && doc.diagnostics.empty(), "测试源必须是合法XML");
  const auto children = disa_xml_children(doc, *doc.root_index, type);
  require(children.size() == 1, "测试源必须只有一个所属对象");
  return children.front();
}

std::string tolerance(std::string type, std::string is_zero, std::string limit) {
  return "<Tolerance><ToleranceType>" + type + "</ToleranceType><IsZero>" + is_zero +
      "</IsZero><LimitsValue>" + limit + "</LimitsValue></Tolerance>";
}

void positive_values_keep_order_and_owner() {
  auto doc = document(tolerance("DistanceTolerance", "true", "1e-8") +
                      tolerance("AngleTolerance", "false", "-2.5") +
                      tolerance("OffsetTolerance", "1", "0") +
                      tolerance("IntersectionTolerance", "0", "1.25") +
                      tolerance("UserDefined", " \n1\t ", " 42 ") +
                      tolerance("DistanceTolerance", "false", "0.000000007"));
  const auto node = owner(doc);
  require(validate_disa_tolerances(doc, node).empty(), "标准五种类型及有限负值必须通过");
  const auto result = read_disa_tolerances(doc, node);
  require(result.size() == 6 && result[0].type == "DistanceTolerance" && result[0].is_zero && result[0].limit == 1e-8,
          "首条容差必须保留类型、布尔与数值");
  require(result[1].type == "AngleTolerance" && !result[1].is_zero && result[1].limit == -2.5,
          "未规定下界的负值不能被拒绝或归零");
  require(result[2].type == "OffsetTolerance" && result[2].is_zero && result[2].limit == 0 &&
          result[3].type == "IntersectionTolerance" && !result[3].is_zero && result[3].limit == 1.25 &&
          result[4].type == "UserDefined" && result[4].is_zero && result[4].limit == 42,
          "布尔的数字拼写与空白必须按标准标量处理");
  require(result[5].type == "DistanceTolerance" && !result[5].is_zero && result[5].limit == 7e-9,
          "同类型重复声明必须保留原顺序，不得按类型去重");
  const auto empty = document("");
  require(read_disa_tolerances(empty, owner(empty)).empty(), "没有声明容差时不能补合成默认容差");
  for (const auto kind : {"Footprint", "PadStack", "PadShape"}) {
    const auto current = document(tolerance("UserDefined", "false", "-3"), kind);
    const auto values = read_disa_tolerances(current, owner(current, kind));
    require(values.size() == 1 && values.front().limit == -3, "相同helper必须适用于每个容差所属对象");
  }
}

void invalid_declarations_are_source_diagnostics() {
  const auto check = [](const std::string& fields, std::string_view code) {
    const auto doc = document("<Tolerance>" + fields + "</Tolerance>");
    const auto node = owner(doc);
    const auto issues = validate_disa_tolerances(doc, node);
    require(std::any_of(issues.begin(), issues.end(), [&](const auto& item) {
      return item.severity == "blocking" && item.code == code && item.path.find("Tolerance") != std::string::npos;
    }), "坏值必须有指向容差声明的源诊断");
    bool rejected = false;
    try { (void)read_disa_tolerances(doc, node); } catch (const std::invalid_argument&) { rejected = true; }
    require(rejected, "读取helper不能用默认值掩盖非法声明");
  };
  const std::string boolean = "<IsZero>true</IsZero>", number = "<LimitsValue>1e-8</LimitsValue>";
  const std::string type = "<ToleranceType>DistanceTolerance</ToleranceType>";
  for (const auto& fields : {number + type, boolean + type, boolean + number,
                            boolean + boolean + number + type, boolean + number + number + type,
                            boolean + number + type + type})
    check(fields, "INVALID_DISA_CARDINALITY");
  for (const auto value : {"NaN", "INF", "-inf", "1e999", "abc", "1foo", ""})
    check(boolean + "<LimitsValue>" + value + "</LimitsValue>" + type, "INVALID_DISA_NUMBER");
  for (const auto value : {"True", "2", "yes", ""})
    check("<IsZero>" + std::string(value) + "</IsZero>" + number + type, "INVALID_DISA_BOOLEAN");
  check(boolean + number + "<ToleranceType>distance</ToleranceType>", "INVALID_DISA_ENUM");
  check(boolean + number + "<ToleranceType/>", "INVALID_DISA_ENUM");
  check(boolean + "<LimitsValue><X>1</X></LimitsValue>" + type, "INVALID_DISA_SCALAR");
}

void namespace_projection_and_sibling_isolation() {
  auto doc = parse_disa_xml_document(
      "<d:root xmlns:d=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<d:Symbol><d:ID>a</d:ID><d:Tolerance><d:IsZero>0</d:IsZero><d:LimitsValue>-1</d:LimitsValue>"
      "<d:ToleranceType>OffsetTolerance</d:ToleranceType></d:Tolerance></d:Symbol>"
      "<d:Symbol><d:ID>b</d:ID><d:Tolerance><d:IsZero>1</d:IsZero><d:LimitsValue>2</d:LimitsValue>"
      "<d:ToleranceType>UserDefined</d:ToleranceType></d:Tolerance></d:Symbol></d:root>");
  std::vector<std::string> names;
  for (const auto& node : doc.nodes) {
    const auto colon = node.name.find(':');
    names.push_back(node.name.substr(colon == node.name.npos ? 0 : colon + 1));
  }
  const auto nodes = disa_xml_children(doc, *doc.root_index, "Symbol", names);
  require(nodes.size() == 2 && validate_disa_tolerances(doc, nodes[0], names).empty(),
          "源校验helper必须接受现有命名空间名称投影");
  normalize_disa_namespace(doc);
  require(doc.diagnostics.empty(), "标准命名空间必须归一化成功");
  const auto first = read_disa_tolerances(doc, nodes[0]);
  const auto second = read_disa_tolerances(doc, nodes[1]);
  require(first.size() == 1 && first[0].type == "OffsetTolerance" && first[0].limit == -1 &&
          second.size() == 1 && second[0].type == "UserDefined" && second[0].limit == 2,
          "容差只能归属原对象，不得从同级对象或全局状态串入");
}
}  // namespace

int main() {
  try {
    positive_values_keep_order_and_owner();
    invalid_declarations_are_source_diagnostics();
    namespace_projection_and_sibling_isolation();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
