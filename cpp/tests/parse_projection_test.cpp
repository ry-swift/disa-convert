#include "../src/disa_parse_internal.hpp"
#include "../src/disa_semantics.hpp"
#include "disa_converter/string_utils.hpp"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {
using namespace disa_converter;
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::string field(std::string name, const std::string& value, bool prefix = false) {
  if (prefix) name = "d:" + name;
  return "<" + name + ">" + value + "</" + name + ">";
}
std::string source(bool fallback = false, bool prefix = false, std::string style = {}, bool hidden = true) {
  const auto f = [&](const std::string& name, const std::string& value) { return field(name, value, prefix); };
  const auto ellipse = f("Ellipse2D", f("ID", "e") + f("CenterPoint", f("X", "0") + f("Y", "0")) +
                                     f("RadiusX", "20") + f("RadiusY", "10"));
  const auto shape = f("SymbolShape", f("ID", "sh") + f("Shape", "e") + style);
  const auto suppressed = hidden ? f("SymbolShape", f("ID", "hidden") + f("Shape", "e") +
                                                   f("LineVisible", "false")) : "";
  const auto refs = f("Shapes", "sh") + (hidden ? f("Shapes", "hidden") : "") + f("Shapes", "sh");
  const auto symbol = f("Symbol", f("ID", "s") + f("Name", "test") +
                                 (fallback ? "" : f("SubPart", f("Name", "1") + refs)));
  return (prefix ? "<d:root xmlns:d=\"" : "<root xmlns=\"") +
         std::string(kDisaSymbolPackageXmlNamespace) + "\">" + ellipse + shape + suppressed + symbol +
         (prefix ? "</d:root>" : "</root>");
}
template <typename Diagnostic>
void same_diagnostics(const std::vector<Diagnostic>& a, const std::vector<Diagnostic>& b) {
  require(a.size() == b.size(), "诊断数量不一致");
  for (std::size_t i = 0; i < a.size(); ++i)
    require(a[i].severity == b[i].severity && a[i].code == b[i].code &&
            a[i].message == b[i].message && a[i].path == b[i].path, "完整诊断或顺序不一致");
}
void same_projection(const std::string& xml) {
  const auto standalone = parse_disa_symbol_package_xml(xml);
  SymbolLibraryIR projected;
  const auto combined = detail::parse_disa_symbol_package_document(detail::parse_disa_xml_document(xml), &projected);
  same_diagnostics(standalone.diagnostics, combined.diagnostics);
  require(has_blocking_disa_diagnostic(standalone) == has_blocking_disa_diagnostic(combined), "阻断状态不一致");
  if (has_blocking_disa_diagnostic(standalone)) require(projected.symbols.empty(), "阻断后不应生成组合投影");
  else require(serialize_gsym(to_symbol_library_ir(standalone)) == serialize_gsym(projected), "组合投影字节不一致");
}
void projection_occurrences() {
  same_projection(source());
  same_projection(source(true));
  same_projection(source(false, true));
  same_projection(source(false, false, "<LineVisible>false</LineVisible><LineColor>FF0000FF</LineColor>"));
  const auto parsed = parse_disa_symbol_package_xml(source());
  require(parsed.diagnostics.size() >= 3, "缺少逐次引用告警");
  require(ends_with(parsed.diagnostics[parsed.diagnostics.size() - 3].path, "Shapes[0]") &&
          ends_with(parsed.diagnostics[parsed.diagnostics.size() - 2].path, "Shapes[1]") &&
          ends_with(parsed.diagnostics.back().path, "Shapes[2]"), "重复及隐藏引用没有保留原诊断路径");
  const auto library = to_symbol_library_ir(parsed);
  require(library.symbols.front().units.front().graphics.size() == 2, "隐藏结果挤掉后续图形");
  auto invalid = source();
  const auto position = invalid.find("<RadiusX>20</RadiusX>");
  invalid.replace(position, std::string("<RadiusX>20</RadiusX>").size(), "<RadiusX>0</RadiusX>");
  same_projection(invalid);
  auto only_hidden = parsed;
  only_hidden.diagnostics.clear();
  only_hidden.symbols.front().subparts.front().shapes = {"hidden"};
  only_hidden.ellipses.front().radius_x = 0;
  const auto rejected = detail::validate_and_project_disa_symbol_package(only_hidden);
  require(has_blocking_disa_diagnostic(only_hidden) && rejected.symbols.empty(), "隐藏非法几何未先校验");
}
void raw_tree_and_owned_parser() {
  const auto xml = source(false, true);
  const auto raw = detail::parse_disa_xml_document(xml);
  auto full = detail::read_semantic_document(xml, false);
  require(full.diagnostics.empty() && full.roots.size() == 1, "规范名视图未识别前缀根");
  require(raw.nodes.size() == full.xml.nodes.size(), "原树节点改变");
  for (std::size_t i = 0; i < raw.nodes.size(); ++i) {
    const auto& a = raw.nodes[i]; const auto& b = full.xml.nodes[i];
    require(a.type == b.type && a.name == b.name && a.text == b.text && a.path == b.path &&
            a.children == b.children && a.attributes.size() == b.attributes.size(), "标准校验改变原 QName 或路径");
    for (std::size_t j = 0; j < a.attributes.size(); ++j)
      require(a.attributes[j].name == b.attributes[j].name && a.attributes[j].value == b.attributes[j].value,
              "标准校验改变原属性");
  }
  for (const auto& node : full.xml.nodes) if (node.name == "d:Name") {
    full.xml.nodes[node.children.front()].text = "owned-tree";
    break;
  }
  SymbolLibraryIR projected;
  const auto package = detail::parse_disa_symbol_package_document(std::move(full.xml), &projected);
  require(!has_blocking_disa_diagnostic(package) && projected.symbols.front().name == "owned-tree",
          "业务入口未接管已解析原树");
  auto dangling = xml;
  dangling.insert(dangling.find("</d:root>"), field("SymbolShape", field("ID", "unused", true) +
                field("Shape", "missing", true), true));
  const auto invalid = detail::read_semantic_document(dangling, false);
  require(std::any_of(invalid.diagnostics.begin(), invalid.diagnostics.end(), [](const auto& d) {
    return d.code == "MISSING_OBJECT_REFERENCE" && d.message.find("d:SymbolShape") != d.message.npos;
  }), "未活动断链或原 QName 路径丢失");
}
void standalone_mutation_and_id_priority() {
  DisaSymbolPackage package;
  package.symbols.push_back({"s", "manual", {{"1", {"same"}, {}}}, {}, {}});
  package.circles.push_back({"c", {}, 2});
  DisaSymbolShapeRecord shape{};
  shape.id = "same"; shape.shape = "c";
  package.symbol_shapes.push_back(std::move(shape));
  DisaSymbolTextRecord text{};
  text.id = "t"; text.text = "text";
  package.texts.push_back(std::move(text));
  package.symbol_texts.push_back({"same", "t", {}});
  validate_disa_symbol_package(package);
  require(!has_blocking_disa_diagnostic(package), "独立校验优先级改变");
  const auto first = to_symbol_library_ir(package);
  require(first.symbols.front().units.front().graphics.front().kind == "circle", "独立投影同 ID 优先级改变");
  package.circles.front().radius = 5;
  const auto second = to_symbol_library_ir(package);
  require(serialize_gsym(first) != serialize_gsym(second), "手工包修改后使用陈旧投影");
  DisaSymbolAttributeRecord attribute{};
  attribute.id = "same"; attribute.key = "extra"; attribute.value = "value";
  package.attributes.push_back(std::move(attribute));
  require(to_symbol_library_ir(package).symbols.front().units.front().graphics.front().kind == "circle",
          "独立投影 Attribute 与图形同 ID 行为改变");
}
void footprint_owned_parser() {
  std::ifstream file(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/standard-smd.dfoo");
  require(bool(file), "缺少封装夹具");
  std::ostringstream text; text << file.rdbuf();
  const auto xml = text.str();
  const auto standalone = parse_disa_footprint_package_xml(xml);
  auto full = detail::read_semantic_document(xml, true);
  require(full.diagnostics.empty(), "标准封装校验失败");
  const auto combined = detail::parse_disa_footprint_package_document(std::move(full.xml));
  same_diagnostics(standalone.diagnostics, combined.diagnostics);
  require(serialize_gftp(standalone.ir) == serialize_gftp(combined.ir), "封装接管解析字节不一致");
}
}  // namespace
int main() {
  try {
    projection_occurrences(); raw_tree_and_owned_parser(); standalone_mutation_and_id_priority(); footprint_owned_parser();
    std::cout << "解析接管与符号投影复用测试通过\n";
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
