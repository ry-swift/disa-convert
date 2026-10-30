#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/string_utils.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>
#include <utility>

using namespace disa_converter;
namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
std::vector<const SExprNode*> children(const SExprNode& node, std::string_view head) {
  std::vector<const SExprNode*> found;
  for (const auto& item : node.items)
    if (item.is_list() && !item.items.empty() && item.items[0].value == head) found.push_back(&item);
  return found;
}
const SExprNode& one(const SExprNode& node, std::string_view head) {
  const auto found = children(node, head);
  require(found.size() == 1, "目标节点必须唯一");
  return *found.front();
}
bool hidden(const SExprNode& node) {
  return std::any_of(node.items.begin(), node.items.end(), [](const auto& n) { return n.value == "hide"; });
}
std::size_t visible_texts(const SExprNode& unit, const std::string& value) {
  const auto texts = children(unit, "text");
  return std::count_if(texts.begin(), texts.end(), [&](const auto* text) {
    const auto effects = children(*text, "effects");
    return text->items[1].value == value && (effects.empty() || !hidden(*effects.front()));
  });
}
void replace_field(std::string& value, const std::string& field, const std::string& replacement) {
  const auto at = value.find(field);
  require(at != value.npos, "夹具字段不存在");
  value.replace(at, field.size(), replacement);
}
void erase_field(std::string& value, const std::string& field) { replace_field(value, field, ""); }
std::string source(bool historical = false) {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/subparts.dsym");
  require(bool(input), "缺少双部件夹具");
  std::string text{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
  if (historical) return text;
  // 原夹具只读；分别验证共同隐藏属性与独立属性的兼容告警。
  for (const auto& id : {"secretA", "custom", "shared", "shared"})
    erase_field(text, "<Shapes>" + std::string(id) + "</Shapes>");
  for (const auto& id : {"refA", "refB", "valueA", "valueB"}) {
    const auto field = "<ID>" + std::string(id) + "</ID>";
    replace_field(text, field, field + "<ValueVisible>false</ValueVisible>");
  }
  replace_field(text, "<Value>D?B</Value>", "<Value>D?A</Value>");
  replace_field(text, "<Value>B_VALUE</Value>", "<Value>A_VALUE</Value>");
  return text;
}
CliResult convert(const std::string& xml) {
  ConversionRequest request{};
  request.input_name = "dual.dsym";
  request.input_format = "disa-xml-dsym";
  request.output_format = "gsch-symbol-lib";
  return run_conversion(request, xml);
}
bool diagnosed(const CliResult& result, std::string_view code) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [&](const auto& d) { return d.code == code; });
}
void isolated_subparts() {
  const auto historical = convert(source(true));
  require(historical.ok && diagnosed(historical, "SUBPART_ATTRIBUTE_TEXT_STATIC"),
          "独立子件属性保留数据与显示，同时告警专用编辑行为限制");
  const auto package = parse_disa_symbol_package_xml(source());
  require(!has_blocking_disa_diagnostic(package), "共同隐藏属性必须可转换");
  const auto model = to_symbol_library_ir(package).symbols.front();
  require(model.units.size() == 2 && model.units[0].source_name == "A" && model.units[1].source_name == "B",
          "源部件名称与顺序必须保留");
  require(!model.units[0].properties.empty() && !model.units[1].properties.empty(), "隐藏属性同样保留各子件位置及归属");
  const auto result = convert(source());
  require(result.ok && !diagnosed(result, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "等价双部件转换必须成功");
  const auto document = parse_s_expr_document(result.artifacts.front().content);
  const auto& symbol = one(document.expressions.front(), "symbol");
  require(hidden(one(symbol, "pin_names")) && hidden(one(symbol, "pin_numbers")), "完整独立标签须隐藏原生标签");
  std::set<std::string> keys;
  for (const auto* p : children(symbol, "property")) {
    require(!starts_with(p->items[1].value, "DISA.Semantics/"), "不得生成内部语义属性");
    require(keys.insert(p->items[1].value).second && hidden(one(*p, "effects")), "父属性必须唯一并隐藏");
    if (p->items[1].value == "Reference") {
      require(p->items[2].value == "D?A" && one(*p, "id").items[1].value == "0", "父位号值与编号必须保留");
      require(one(*p, "at").items[3].value == "90", "父属性角度使用度");
    }
  }
  require(keys == std::set<std::string>{"Reference", "Value", "Footprint", "Datasheet"}, "只提升四个标准父属性");
  const auto units = children(symbol, "symbol");
  require(units.size() == 2 && units[0]->items[1].value == "Dual_1_1" && units[1]->items[1].value == "Dual_2_1",
          "单元必须独立可选");
  require(one(one(*units[0], "polyline"), "pts").items[1].items[1].value == "0" &&
          one(one(*units[1], "polyline"), "pts").items[1].items[1].value == "10", "A/B 图形必须独立归属");
  for (const auto* u : units)
    require(children(*u, "property").empty() && children(*u, "pin").size() == 2, "子单元只含自己的引脚与图形");
  require(visible_texts(*units[0], "A1") == 1 && visible_texts(*units[0], "HIDDEN_A2") == 0 &&
          visible_texts(*units[0], "1") == 1 && visible_texts(*units[0], "2") == 1 &&
          visible_texts(*units[0], "B1") == 0, "A 标签与独立可见性必须保留");
  require(visible_texts(*units[1], "B1") == 1 && visible_texts(*units[1], "11") == 0 &&
          visible_texts(*units[1], "12") == 1 && visible_texts(*units[1], "A1") == 0,
          "B 标签与独立可见性必须保留");
}
void property_boundaries() {
  for (const auto& visibility : {"", "true", "false"}) {
    auto xml = source();
    replace_field(xml, "<ID>refA</ID><ValueVisible>false</ValueVisible>", "<ID>refA</ID>" +
        (std::string(visibility).empty() ? "" : "<ValueVisible>" + std::string(visibility) + "</ValueVisible>"));
    const auto result = convert(xml);
    require(result.ok, "可见子件属性保留在各自子件，不再阻断库文件转换");
  }
  for (int missing = 1; missing <= 3; ++missing) {
    auto xml = source();
    if (missing & 1) for (const auto& id : {"refA", "refB"}) erase_field(xml, "<Shapes>" + std::string(id) + "</Shapes>");
    if (missing & 2) for (const auto& id : {"valueA", "valueB"}) erase_field(xml, "<Shapes>" + std::string(id) + "</Shapes>");
    const auto package = parse_disa_symbol_package_xml(xml);
    require(!has_blocking_disa_diagnostic(package), "缺少标准父属性仍可补齐");
    const auto library = to_symbol_library_ir(package);
    for (const auto& property : library.symbols.front().properties) {
      const bool synthesized = property.key == "Footprint" || property.key == "Datasheet" ||
          (property.key == "Reference" && (missing & 1)) || (property.key == "Value" && (missing & 2));
      require(property.synthesized == synthesized && (property.hidden == true) ==
          (!synthesized || property.key == "Footprint" || property.key == "Datasheet"), "补齐属性可见性错误");
    }
  }
}
void text_angles() {
  auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(source()));
  auto& unit = library.symbols.front().units.front();
  unit.pins.front().at->rotation = 90;
  unit.pins.front().name_at->rotation = -90;
  unit.pins.front().number_at->rotation = 90;
  SymbolGraphic text;
  text.kind = "text"; text.value = "SLANTED"; text.at = Placement2D{1, 2, 45};
  GraphicItemIR item{};
  item.kind = "text"; item.graphic = std::move(text);
  unit.graphics.push_back(std::move(item));
  const auto document = parse_s_expr_document(serialize_gsym(library));
  const auto& emitted = *children(one(document.expressions.front(), "symbol"), "symbol").front();
  const auto texts = children(emitted, "text");
  for (const auto& entry : {std::pair{"SLANTED", "450"}, {"A1", "-900"}, {"1", "900"}}) {
    const auto* value = entry.first;
    const auto* angle = entry.second;
    const auto found = std::find_if(texts.begin(), texts.end(), [&](const auto* t) { return t->items[1].value == value; });
    require(found != texts.end() && one(**found, "at").items[3].value == angle, "图形文本使用十分之一度");
  }
  require(one(*children(emitted, "pin").front(), "at").items[3].value == "90", "引脚仍使用度");
  require(unit.pins.front().name_at->rotation == -90, "导出不能修改 IR");
}
void label_boundaries() {
  for (const bool names : {true, false}) {
    auto xml = source();
    erase_field(xml, names ? "<Text>pn1t</Text>" : "<Text>nn1t</Text>");
    const auto result = convert(xml);
    require(!result.ok && result.artifacts.empty() && diagnosed(result, "TARGET_SEMANTICS_UNCONFIRMED"),
            "混合定位和独立隐藏不能丢失后成功");
  }
  auto native = source();
  for (const auto& id : {"pn2t", "nn3t"})
    replace_field(native, "<Text>" + std::string(id) + "</Text><ValueVisible>false</ValueVisible>",
                         "<Text>" + std::string(id) + "</Text>");
  for (const auto& id : {"pn1t", "pn2t", "pn3t", "pn4t", "nn1t", "nn2t", "nn3t", "nn4t"})
    erase_field(native, "<Text>" + std::string(id) + "</Text>");
  const auto defaults = convert(native);
  require(defaults.ok && diagnosed(defaults, "PIN_LABEL_POSITION_APPROXIMATED"), "源未指定位置时允许原生布局");
  auto invisible = source();
  for (const auto& id : {"p1", "p2", "p3", "p4"}) {
    const auto field = "<ID>" + std::string(id) + "</ID>";
    replace_field(invisible, field, field + "<PinVisible>false</PinVisible>");
  }
  erase_field(invisible, "<Text>pn4t</Text>");
  require(convert(invisible).ok, "隐藏引脚不应触发不可见标签定位损失");
}
}
int main() {
  try { isolated_subparts(); property_boundaries(); text_angles(); label_boundaries(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
