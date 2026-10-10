#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/sexpr.hpp"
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
    if (item.kind == SExprNodeKind::List && !item.items.empty() && item.items[0].value == head) found.push_back(&item);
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
std::string source() {
  std::ifstream input(std::string(DISA_CONVERTER_FIXTURE_ROOT) + "/cpp/tests/fixtures/subparts.dsym");
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
CliResult convert(const std::string& xml) {
  return run_conversion({.input_name = "dual.dsym", .input_format = "disa-xml-dsym",
                         .output_format = "gsch-symbol-lib"}, xml);
}
void erase_field(std::string& value, const std::string& field) {
  const auto at = value.find(field);
  require(at != value.npos, "夹具字段不存在");
  value.erase(at, field.size());
}
void replace_field(std::string& value, const std::string& field, const std::string& replacement) {
  const auto at = value.find(field);
  require(at != value.npos, "夹具字段不存在");
  value.replace(at, field.size(), replacement);
}
void require_label_warnings(const CliResult& result, bool names, bool numbers) {
  std::set<std::string> actual;
  for (const auto& diagnostic : result.diagnostics) {
    if (diagnostic.code != "PIN_LABEL_POSITION_APPROXIMATED") continue;
    require(diagnostic.severity == "warning" && diagnostic.category == "compatibility",
            "标签近似诊断级别与分类必须保持不变");
    require(actual.insert(diagnostic.message).second, "同类标签近似只能告警一次");
  }
  std::set<std::string> expected;
  for (const bool is_name : {true, false}) {
    if (!(is_name ? names : numbers)) continue;
    expected.insert(std::string("Dual") + (is_name ? ": 引脚名称" : ": 引脚编号") +
        "缺少完整文本位置，统一采用原生标签；位置及逐引脚标签可见性可能近似。");
  }
  require(actual == expected, "标签近似诊断必须准确区分名称和编号，且保留原文");
}
void isolated_subparts() {
  const auto package = parse_disa_symbol_package_xml(source());
  require(!has_blocking_disa_diagnostic(package), "双部件夹具必须合法");
  const auto library = to_symbol_library_ir(package);
  const auto& model = library.symbols.front();
  require(model.units.size() == 2 && model.units[0].source_name == "A" && model.units[1].source_name == "B",
          "源部件名称与顺序必须保留");
  require(model.units[0].properties.size() == 5 && model.units[1].properties.size() == 3,
          "属性归属依赖引用，不能通过键名猜测");
  const auto result = convert(source());
  require(result.ok, "双部件转换必须成功");
  require_label_warnings(result, false, false);
  require(std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& d) {
    return d.code == "SUBPART_ATTRIBUTE_TEXT_STATIC";
  }), "必须告知属性联动损失");
  const auto document = parse_s_expr_document(result.artifacts.front().content);
  const auto& symbol = one(document.expressions.front(), "symbol");
  require(hidden(one(symbol, "pin_names")) && hidden(one(symbol, "pin_numbers")), "原生标签须在符号级隐藏");
  std::set<std::string> keys;
  for (const auto* p : children(symbol, "property")) {
    require(keys.insert(p->items[1].value).second, "父属性键必须唯一");
    require(hidden(one(*p, "effects")), "重复父属性及默认空字段必须隐藏");
    if (p->items[1].value == "Reference") {
      require(p->items[2].value == "D?A", "首部件值不得按 XML 对象顺序取值或裁剪后缀");
      require(one(*p, "id").items[1].value == "0", "Reference 必须使用固定编号");
      require(one(*p, "at").items[3].value == "90", "父属性角度仍使用度");
    }
  }
  require(keys == std::set<std::string>{"Reference", "Value", "Footprint", "Datasheet"},
          "父级只能保留四个标准属性，不能生成额外隐藏字段");
  const auto units = children(symbol, "symbol");
  require(units.size() == 2 && units[0]->items[1].value == "Dual_1_1" && units[1]->items[1].value == "Dual_2_1",
          "单元必须独立可选");
  require(one(one(*units[0], "polyline"), "pts").items[1].items[1].value == "0" &&
          one(one(*units[1], "polyline"), "pts").items[1].items[1].value == "10", "A/B 图形必须独立归属");
  for (const auto* u : units) {
    require(children(*u, "property").empty() && children(*u, "pin").size() == 2, "子单元只含自己的引脚和图形");
    require(visible_texts(*u, "SHARED") == 1, "共享引用必须分别显示一次");
  }
  require(visible_texts(*units[0], "D?A") == 1 && visible_texts(*units[0], "A_VALUE") == 1 &&
          visible_texts(*units[0], "D?B") == 0 && visible_texts(*units[0], "SECRET_A") == 0 &&
          visible_texts(*units[0], "A1") == 1 && visible_texts(*units[0], "HIDDEN_A2") == 0 &&
          visible_texts(*units[0], "1") == 1 && visible_texts(*units[0], "2") == 1, "A 的内容和可见性必须独立");
  require(visible_texts(*units[1], "D?B") == 1 && visible_texts(*units[1], "B_VALUE") == 1 &&
          visible_texts(*units[1], "D?A") == 0 && visible_texts(*units[1], "B1") == 1 &&
          visible_texts(*units[1], "11") == 0 && visible_texts(*units[1], "12") == 1, "B 名称和编号可见性必须分别处理");
  const auto a_texts = children(*units[0], "text");
  const auto ref = *std::find_if(a_texts.begin(), a_texts.end(), [](const auto* t) { return t->items[1].value == "D?A"; });
  require(one(*ref, "at").items[3].value == "900" && one(one(*ref, "effects"), "justify").items[1].value == "right",
          "部件属性角度、字体和对齐必须保留");
}
void property_visibility_boundaries() {
  for (const auto& key : {"Reference", "Value", "Footprint", "Datasheet"}) {
    for (const auto& visibility : {"", "true", "false"}) {
      auto xml = source();
      std::string replacement = "<ID>refA</ID><Key>" + std::string(key) + "</Key>";
      if (std::string(visibility) != "")
        replacement += "<ValueVisible>" + std::string(visibility) + "</ValueVisible>";
      replace_field(xml, "<ID>refA</ID><Key>Reference</Key>", replacement);
      const auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(xml));
      const auto& symbol = library.symbols.front();
      const auto& properties = symbol.units.front().properties;
      const auto original = std::find_if(properties.begin(), properties.end(),
          [&](const auto& p) { return p.key == key; });
      require(original != properties.end() && (original->hidden == true) == (std::string(visibility) == "false"),
              "父级投影不能改变部件内的源可见性");
      const auto parent = std::find_if(symbol.properties.begin(), symbol.properties.end(),
          [&](const auto& p) { return p.key == key; });
      require(parent != symbol.properties.end() && parent->hidden == true && !parent->synthesized,
              "源属性的父级重复副本必须隐藏");
      const auto result = convert(xml);
      require(result.ok, "各类属性的可见性输入必须可转换");
      const auto document = parse_s_expr_document(result.artifacts.front().content);
      const auto units = children(one(document.expressions.front(), "symbol"), "symbol");
      require(visible_texts(*units.front(), "D?A") == (std::string(visibility) == "false" ? 0U : 1U),
              "true 和缺省必须显示，false 必须隐藏");
    }
  }
  for (int missing = 1; missing <= 3; ++missing) {
    auto xml = source();
    if (missing & 1) for (const auto& id : {"refA", "refB"})
      erase_field(xml, "<Shapes>" + std::string(id) + "</Shapes>");
    if (missing & 2) for (const auto& id : {"valueA", "valueB"})
      erase_field(xml, "<Shapes>" + std::string(id) + "</Shapes>");
    const auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(xml));
    for (const auto& property : library.symbols.front().properties) {
      const bool synthesized = property.key == "Footprint" || property.key == "Datasheet" ||
          (property.key == "Reference" && (missing & 1)) || (property.key == "Value" && (missing & 2));
      const bool expected_hidden = !synthesized || property.key == "Footprint" || property.key == "Datasheet";
      require(property.synthesized == synthesized && (property.hidden == true) == expected_hidden,
              "补齐位号和 Value 必须可见，源副本和默认空字段必须隐藏");
    }
    const auto result = convert(xml);
    require(result.ok, "缺少全部或部分位号和 Value 时必须可转换");
    const auto document = parse_s_expr_document(result.artifacts.front().content);
    for (const auto* property : children(one(document.expressions.front(), "symbol"), "property")) {
      const auto& key = property->items[1].value;
      const bool expected_hidden = key == "Footprint" || key == "Datasheet" ||
          (key == "Reference" && !(missing & 1)) || (key == "Value" && !(missing & 2));
      require(hidden(one(*property, "effects")) == expected_hidden, "导出必须保留默认属性的可见性");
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
  unit.graphics.push_back({.kind = "text", .graphic = std::move(text)});
  const auto document = parse_s_expr_document(serialize_gsym(library));
  const auto& emitted = *children(one(document.expressions.front(), "symbol"), "symbol").front();
  const auto texts = children(emitted, "text");
  for (const auto& [value, angle] : {std::pair{"SLANTED", "450"}, {"A1", "-900"},
                                    {"1", "900"}, {"A_VALUE", "0"}}) {
    const auto found = std::find_if(texts.begin(), texts.end(), [&](const auto* t) { return t->items[1].value == value; });
    require(found != texts.end() && one(**found, "at").items[3].value == angle,
            "普通文本、引脚名称与编号须按十分之一度输出");
  }
  require(one(*children(emitted, "pin").front(), "at").items[3].value == "90", "引脚角度仍使用度");
  require(unit.pins.front().name_at->rotation == -90, "导出不能修改 IR 中的度数");
}
void legacy_positions() {
  for (const bool names : {true, false}) {
    auto xml = source();
    erase_field(xml, names ? "<Text>pn1t</Text>" : "<Text>nn1t</Text>");
    const auto result = convert(xml);
    require(result.ok, "混合位置历史输入必须可转换");
    require_label_warnings(result, names, !names);
    const auto document = parse_s_expr_document(result.artifacts.front().content);
    const auto& symbol = one(document.expressions.front(), "symbol");
    require(names ? !hidden(one(symbol, "pin_names")) : children(symbol, "pin_numbers").empty(),
            "缺少一种标签的位置，只对该类使用原生显示");
    const auto units = children(symbol, "symbol");
    require(visible_texts(*units[0], names ? "A1" : "1") == 0 &&
            visible_texts(*units[1], names ? "B2" : "12") == 0, "不能同时生成原生与独立标签");
    require(visible_texts(*units[0], names ? "1" : "A1") == 1, "另一类完整标签仍保留原始位置");
    const auto pins = children(*units[0], "pin");
    require(one(*pins[0], "name").items[1].value == "A1" && one(*pins[0], "number").items[1].value == "1",
            "电气名称和编号不能丢失");
  }
  auto xml = source();
  for (const auto& id : {"pn1t", "pn2t", "pn3t", "pn4t", "nn1t", "nn2t", "nn3t", "nn4t"})
    erase_field(xml, "<Text>" + std::string(id) + "</Text>");
  const auto result = convert(xml);
  require(result.ok, "完全无引脚文本位置的历史输入必须可转换");
  require_label_warnings(result, true, true);
}
void label_warning_boundaries() {
  auto empty = source();
  for (const auto& value : {"A1", "HIDDEN_A2", "B1", "B2", "1", "2", "11", "12"})
    replace_field(empty, "<Value>" + std::string(value) + "</Value>", "<Value></Value>");
  for (const auto& id : {"pn1t", "pn2t", "pn3t", "pn4t", "nn1t", "nn2t", "nn3t", "nn4t"})
    erase_field(empty, "<Text>" + std::string(id) + "</Text>");
  const auto empty_result = convert(empty);
  require(empty_result.ok, "空标签必须可转换");
  require_label_warnings(empty_result, false, false);

  auto invisible = source();
  for (const auto& id : {"p1", "p2", "p3", "p4"}) {
    const auto field = "<ID>" + std::string(id) + "</ID>";
    replace_field(invisible, field, field + "<PinVisible>false</PinVisible>");
  }
  erase_field(invisible, "<Text>pn4t</Text>");
  erase_field(invisible, "<Text>nn4t</Text>");
  const auto invisible_result = convert(invisible);
  require(invisible_result.ok, "隐藏引脚必须可转换");
  require_label_warnings(invisible_result, false, false);

  for (const bool names : {true, false}) {
    auto later_unit = source();
    for (const auto& value : {"A1", "HIDDEN_A2", "1", "2"})
      replace_field(later_unit, "<Value>" + std::string(value) + "</Value>", "<Value></Value>");
    erase_field(later_unit, names ? "<Text>pn4t</Text>" : "<Text>nn4t</Text>");
    const auto result = convert(later_unit);
    require(result.ok, "仅后续部件有标签时必须可转换");
    require_label_warnings(result, names, !names);
  }
}
}
int main() {
  try { isolated_subparts(); property_visibility_boundaries(); text_angles(); legacy_positions(); label_warning_boundaries(); }
  catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
  return 0;
}
