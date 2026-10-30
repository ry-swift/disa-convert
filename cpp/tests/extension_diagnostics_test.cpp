#include "disa_converter/converter.hpp"
#include "disa_converter/string_utils.hpp"
#include "../src/disa_semantics.hpp"

#include <algorithm>
#include <initializer_list>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace disa_converter;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}
std::string root(const std::string& body, std::string_view attributes = {}) {
  return "<root xmlns=\"" + std::string(detail::kSemanticNamespace) + "\"" +
         std::string(attributes) + ">" + body + "</root>";
}
std::string symbol(const std::string& fields = {}) {
  return "<Symbol><ID>s1</ID><Name>test</Name>" + fields + "</Symbol>";
}
std::size_t count(const std::vector<Diagnostic>& diagnostics, std::string_view code) {
  return static_cast<std::size_t>(std::count_if(diagnostics.begin(), diagnostics.end(), [&](const auto& d) {
    return d.code == code;
  }));
}
std::vector<Diagnostic> details(const std::vector<Diagnostic>& diagnostics) {
  std::vector<Diagnostic> out;
  for (const auto& diagnostic : diagnostics)
    if (diagnostic.code == "UNSUPPORTED_DISA_FIELD" || diagnostic.code == "UNSUPPORTED_DISA_OBJECT_TYPE")
      out.push_back(diagnostic);
  return out;
}
void located(const Diagnostic& diagnostic, std::initializer_list<std::string_view> fragments) {
  require(diagnostic.severity == "blocking" && diagnostic.category == "parser", "扩展明细的严重性或分类错误");
  for (const auto fragment : fragments)
    require(diagnostic.message.find(fragment) != diagnostic.message.npos,
            "诊断缺少定位片段 " + std::string(fragment) + ": " + diagnostic.message);
}
CliResult rejected(const std::string& xml, bool footprint = false) {
  ConversionRequest request{};
  request.input_name = footprint ? "test.dfoo" : "test.dsym";
  request.input_format = footprint ? "disa-xml-dfoo" : "disa-xml-dsym";
  const auto result = run_conversion(request, xml);
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && result.output_files.empty(),
          "扩展输入必须阻断且不能产生输出");
  require(count(result.diagnostics, "DISA_EXTENSION_UNSUPPORTED") == 1, "每份扩展输入必须保留且仅保留一条汇总");
  auto summary = std::find_if(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.code == "DISA_EXTENSION_UNSUPPORTED";
  });
  require(std::none_of(summary, result.diagnostics.end(), [](const auto& d) {
    return d.code == "UNSUPPORTED_DISA_FIELD" || d.code == "UNSUPPORTED_DISA_OBJECT_TYPE";
  }), "扩展明细必须出现在汇总之前");
  return result;
}

void fields_are_distinct_and_ordered() {
  const auto xml = root("<FontDefinition><ID>f1</ID><lineSpace>1</lineSpace><FutureFlag/>"
                        "<lineSpace>2</lineSpace></FontDefinition>" + symbol("<homogeneous>true</homogeneous>"));
  const auto result = rejected(xml);
  const auto found = details(result.diagnostics);
  require(found.size() == 4, "每个未知字段出现位置都应有独立明细");
  located(found[0], {"FontDefinition/lineSpace", "ID=f1", "$.FontDefinition[0].lineSpace[0]"});
  located(found[1], {"FontDefinition/FutureFlag", "ID=f1", "$.FontDefinition[0].FutureFlag[0]"});
  located(found[2], {"FontDefinition/lineSpace", "ID=f1", "$.FontDefinition[0].lineSpace[1]"});
  located(found[3], {"Symbol/homogeneous", "ID=s1", "$.Symbol[0].homogeneous[0]"});
  const auto repeated = rejected(xml);
  require(result_to_json(result) == result_to_json(repeated), "相同输入的诊断顺序必须可重复");
}

void attributes_cover_all_known_node_kinds() {
  const auto xml = root(
      "<Symbol custom=\"secret-object\"><ID>s1</ID><Name x:flag=\"secret-name\">test</Name>"
      "<SubPart extra=\"secret-complex\"><Name>1</Name></SubPart></Symbol>"
      "<Rectangle><ID>r1</ID><Position axis=\"secret-point\"><X>0</X><Y>0</Y></Position>"
      "<Width>1</Width><Height>1</Height></Rectangle>",
      " xmlns:x=\"urn:extension\" extra=\"secret-root\"");
  const auto result = rejected(xml);
  const auto found = details(result.diagnostics);
  require(found.size() == 5, "根、对象、复杂字段和标量字段的属性均须定位，xmlns 不应误报");
  located(found[0], {"root/@extra", "$/@extra"});
  located(found[1], {"Symbol/@custom", "ID=s1", "$.Symbol[0]/@custom"});
  located(found[2], {"Symbol/Name/@x:flag", "ID=s1", "$.Symbol[0].Name[0]/@x:flag"});
  located(found[3], {"SubPart/@extra", "ID=s1", "$.Symbol[0].SubPart[0]/@extra"});
  located(found[4], {"Position2D/@axis", "ID=r1", "$.Rectangle[0].Position[0]/@axis"});
  for (const auto& diagnostic : result.diagnostics)
    require(diagnostic.message.find("secret-") == diagnostic.message.npos, "诊断不得输出属性值");
}

void unknown_subtrees_report_only_their_entry() {
  const auto xml = root(
      "<Future hidden=\"secret-object\"><ID>u1</ID><Deep hidden=\"secret-child\"><Nested/></Deep></Future>"
      "<FontDefinition><ID>f1</ID><future hidden=\"secret-field\"><Deep><Nested/></Deep></future>"
      "</FontDefinition>" + symbol());
  const auto result = rejected(xml);
  const auto found = details(result.diagnostics);
  require(found.size() == 2 && found[0].code == "UNSUPPORTED_DISA_OBJECT_TYPE" &&
          found[1].code == "UNSUPPORTED_DISA_FIELD", "未知子树只应报告对象或字段入口");
  located(found[0], {"root/Future", "ID=u1", "$.Future[0]"});
  located(found[1], {"FontDefinition/future", "ID=f1", "$.FontDefinition[0].future[0]"});
  for (const auto& diagnostic : found)
    require(diagnostic.message.find("Deep") == diagnostic.message.npos &&
            diagnostic.message.find("secret-") == diagnostic.message.npos, "未知子树明细发生级联或泄露");
}

void namespaces_keep_original_qnames_and_paths() {
  const auto xml = "<d:root xmlns:d=\"" + std::string(detail::kSemanticNamespace) + "\" xmlns:x=\"urn:extension\">"
      "<d:Symbol><d:ID>s1</d:ID><d:Name>test</d:Name><x:homogeneous><x:Deep/></x:homogeneous>"
      "</d:Symbol><x:Future><d:ID>u1</d:ID><x:Deep/></x:Future></d:root>";
  const auto found = details(rejected(xml).diagnostics);
  require(found.size() == 2 && found[1].code == "UNSUPPORTED_DISA_OBJECT_TYPE", "外部命名空间应按所在角色报告入口");
  located(found[0], {"Symbol/x:homogeneous", "ID=s1", "$.d:Symbol[0].x:homogeneous[0]"});
  located(found[1], {"root/x:Future", "ID=u1", "$.x:Future[0]"});
  const auto bad_root = detail::read_semantic_document(
      "<Future xmlns=\"" + std::string(detail::kSemanticNamespace) + "\"><Child/></Future>", false);
  require(count(bad_root.diagnostics, "XML_NAMESPACE_MISMATCH") == 1 && details(bad_root.diagnostics).empty() &&
          count(bad_root.diagnostics, "DISA_EXTENSION_UNSUPPORTED") == 0, "非法根应优先报告原 XML 错误");
}

void legal_fields_remain_declared() {
  const auto xml = root(
      "<Rectangle><ID>r1</ID><Position><X>1</X><Y>2</Y></Position><Width>1</Width><Height>2</Height></Rectangle>"
      "<FontDefinition><ID>f1</ID><LineSpace>0</LineSpace></FontDefinition>" +
      symbol("<IsHomogeneous>false</IsHomogeneous>"));
  const auto result = detail::read_semantic_document(xml, false);
  require(result.diagnostics.empty(), "合法的 Position、LineSpace 和 IsHomogeneous 不得被误报为扩展");
  const auto footprint = rejected(root("<Footprint><ID>fp1</ID><Name>test</Name><future/></Footprint>"), true);
  const auto found = details(footprint.diagnostics);
  require(found.size() == 1, "DFOO 也应只有一条未知字段明细");
  located(found.front(), {"Footprint/future", "ID=fp1", "$.Footprint[0].future[0]"});
}

void scalar_structure_and_extension_locations_are_both_preserved() {
  const auto xml = root(
      "<Symbol><ID>s1</ID><Name><x:Foreign hidden=\"secret-foreign\"><x:Deep/></x:Foreign>"
      "<Inline hidden=\"secret-inline\"/></Name></Symbol>", " xmlns:x=\"urn:extension\"");
  const auto result = rejected(xml);
  require(count(result.diagnostics, "INVALID_DISA_SCALAR") == 2, "扩展明细不能替代非法标量结构检查");
  const auto found = details(result.diagnostics);
  require(found.size() == 2, "非法标量后代的外部元素和属性不能漏报或级联");
  located(found[0], {"Name/x:Foreign", "ID=s1", "$.Symbol[0].Name[0].x:Foreign[0]"});
  located(found[1], {"Name/Inline/@hidden", "ID=s1", "$.Symbol[0].Name[0].Inline[0]/@hidden"});
}

void subtree_suppression_keeps_security_and_reference_checks() {
  const auto unbound = rejected(root("<Future><ID>u1</ID><missing:Deep/></Future>" + symbol()));
  require(count(unbound.diagnostics, "XML_NAMESPACE_MISMATCH") > 0 && details(unbound.diagnostics).size() == 1,
          "未知子树仍须全树检查未绑定前缀，但不级联扩展明细");
  const auto duplicate = rejected(root("<Future><ID>s1</ID><Deep/></Future>" + symbol()));
  require(count(duplicate.diagnostics, "DUPLICATE_DISA_ID") == 1, "未知对象不能逃过重复 ID 检查");
  const auto cycle = rejected(root("<Polycurve2D><ID>c1</ID><Curve>c1</Curve><future/></Polycurve2D>" + symbol()));
  require(count(cycle.diagnostics, "CYCLIC_DISA_REFERENCE") == 1 && details(cycle.diagnostics).size() == 1,
          "引用循环提前返回不能丢失扩展明细及兼容汇总");
}

void batch_diagnostics_keep_source_names() {
  const auto first = root(symbol("<firstUnknown/>"));
  const auto second = root(symbol("<secondUnknown/>"));
  ConversionRequest request{};
  request.input_name = "batch"; request.input_format = "disa-xml-dsym";
  request.batch_files = {{"first.dsym", first}, {"second.dsym", second}};
  request.input_directory_name = "batch";
  const auto result = run_conversion(request, {});
  require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && result.output_files.empty(),
          "含扩展的批量输入必须整体拒绝且无输出");
  const auto found = details(result.diagnostics);
  require(found.size() == 2 && count(result.diagnostics, "DISA_EXTENSION_UNSUPPORTED") == 2,
          "批量输入应按源文件保留明细和各自汇总");
  require(starts_with(found[0].message, "first.dsym: ") && starts_with(found[1].message, "second.dsym: "),
          "批量明细必须保留文件名和输入顺序");
  located(found[0], {"Symbol/firstUnknown", "$.Symbol[0].firstUnknown[0]"});
  located(found[1], {"Symbol/secondUnknown", "$.Symbol[0].secondUnknown[0]"});
}

void diagnostic_expansion_is_bounded() {
  const std::string id(65536, 'i');
  std::string fields;
  for (std::size_t i = 0; i < 4096; ++i) fields += "<Future/>";
  const auto xml = [&](const std::string& unknown) {
    return root("<Symbol><ID>" + id + "</ID><Name>test</Name>" + unknown + "</Symbol>");
  };
  const auto resource_failure = [](const CliResult& result) {
    require(!result.ok && result.exit_code == 1 && result.artifacts.empty() && result.output_files.empty() &&
            count(result.diagnostics, "RESOURCE_LIMIT_EXCEEDED") == 1,
            "长 ID 放大的诊断必须按资源预算明确拒绝且无输出");
  };
  ConversionRequest request{};
  request.input_name = "large.dsym"; request.input_format = "disa-xml-dsym";
  resource_failure(run_conversion(request, xml(fields)));

  fields.resize(fields.size() / 2);
  const auto half = xml(fields);
  {
    const auto document = detail::read_semantic_document(half, false);
    require(count(document.diagnostics, "UNSUPPORTED_DISA_FIELD") == 2048 &&
            count(document.diagnostics, "DISA_EXTENSION_UNSUPPORTED") == 1,
            "批量资源用例的单份输入必须低于局部诊断预算");
  }
  request.input_name = "batch";
  request.batch_files = {{"one.dsym", half}, {"two.dsym", half}, {"three.dsym", half}};
  request.input_directory_name = "batch";
  resource_failure(run_conversion(request, {}));
}
}  // namespace

int main() {
  try {
    fields_are_distinct_and_ordered();
    attributes_cover_all_known_node_kinds();
    unknown_subtrees_report_only_their_entry();
    namespaces_keep_original_qnames_and_paths();
    legal_fields_remain_declared();
    scalar_structure_and_extension_locations_are_both_preserved();
    subtree_suppression_keeps_security_and_reference_checks();
    batch_diagnostics_keep_source_names();
    diagnostic_expansion_is_bounded();
    std::cout << "扩展诊断定位与兼容测试通过\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
