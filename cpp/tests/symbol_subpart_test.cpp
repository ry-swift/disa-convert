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
void common_fields() {
  auto xml = source(true);
  replace_field(xml, "<Value>B_VALUE</Value>", "<Value>A_VALUE</Value>");
  const auto model = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front();
  const auto& reference = model.properties.front();
  require(reference.key == "Reference" && reference.value == "D?A" && reference.hidden != true &&
          reference.at->x == 2 && reference.at->y == 3 && reference.at->rotation == 90 &&
          reference.effects->font->size->x == 1.2,
          "原生位号必须保留首原值、源显隐及样式，不能裁剪或强制隐藏");
  const auto value = std::find_if(model.properties.begin(), model.properties.end(),
                                [](const auto& p) { return p.key == "Value"; });
  require(value != model.properties.end() && value->value == "A_VALUE" && value->hidden != true &&
          value->at->x == 2 && value->effects->font->size->x == 1.5, "Value公共字段行为必须保持");
  for (const auto& unit : model.units) {
    require(std::none_of(unit.properties.begin(), unit.properties.end(),
                        [](const auto& property) { return property.key == "Reference" || property.key == "Value"; }),
            "Reference与公共Value不能再生成子件静态文字");
  }
  for (const auto& unit : model.units) for (const auto& pin : unit.pins)
    require(pin.name_effects->font->size->x == 1 && pin.number_effects->font->size->x == 1,
            "字段去重不得改变引脚字号");
  auto missing = source();
  for (const auto& id : {"refA", "refB"}) erase_field(missing, "<Shapes>" + std::string(id) + "</Shapes>");
  const auto empty = to_symbol_library_ir(parse_disa_symbol_package_xml(missing)).symbols.front().properties.front();
  require(empty.key == "Reference" && empty.value.empty() && empty.hidden == true, "缺失位号必须为空且隐藏");
  require(!diagnosed(convert(missing), "SUBPART_REFERENCE_NATIVE"), "没有源Reference时不能生成原生位号告警");
}
void common_field_boundaries() {
  auto base = source(true);
  replace_field(base, "<Value>B_VALUE</Value>", "<Value>A_VALUE</Value>");
  for (const auto& change : {std::pair{"<Value>D?B</Value>", "<Value>Q?B</Value>"},
      {"<Value>D?B</Value>", "<Value>D?BX</Value>"}, {"<Name>B</Name>", "<Name>X</Name>"},
      {"<Shapes>refB</Shapes>", ""}, {"<ID>refB</ID>", "<ID>refB</ID><ValueVisible>false</ValueVisible>"},
      {"<ID>refBt</ID><FontDefinition>font</FontDefinition><FontSize>1.2</FontSize>",
       "<ID>refBt</ID><FontDefinition>font</FontDefinition><FontSize>2.4</FontSize>"}}) {
    auto xml = base;
    replace_field(xml, change.first, change.second);
    const auto result = convert(xml);
    require(result.ok && diagnosed(result, "SUBPART_REFERENCE_NATIVE"), "首源原生位号及其它部件差异必须明确告警");
    const auto model = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front();
    require(model.properties.front().value == "D?A" && model.properties.front().hidden != true,
            "后续部件差异不能覆盖首源位号或改变显隐");
    for (const auto& unit : model.units)
      require(std::none_of(unit.properties.begin(), unit.properties.end(),
                          [](const auto& p) { return p.key == "Reference"; }), "所有部件Reference静态副本必须移除");
  }
  for (const auto& value : {"", "DATA", "D?AX", "D?A"}) for (const bool hidden_a : {false, true})
      for (const bool hidden_b : {false, true}) {
    auto xml = base;
    for (const auto& original : {"D?A", "D?B"})
      replace_field(xml, "<Value>" + std::string(original) + "</Value>", "<Value>" + std::string(value) + "</Value>");
    if (hidden_a) replace_field(xml, "<ID>refA</ID>", "<ID>refA</ID><ValueVisible>false</ValueVisible>");
    if (hidden_b) replace_field(xml, "<ID>refB</ID>", "<ID>refB</ID><ValueVisible>false</ValueVisible>");
    const auto model = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front();
    require(model.properties.front().value == value && (model.properties.front().hidden == true) == hidden_a &&
            model.properties.front().at->x == 2 && model.properties.front().at->y == 3,
            "原生位号只沿用首源原值、坐标和显隐");
    for (const auto& unit : model.units)
      require(std::none_of(unit.properties.begin(), unit.properties.end(),
                          [](const auto& p) { return p.key == "Reference"; }), "相同位号也不能生成静态副本");
  }
  for (const bool hidden : {false, true}) {
    auto package = parse_disa_symbol_package_xml(base);
    for (auto& text : package.texts) if (text.id == "refAt" || text.id == "refBt")
      text.glyphs = std::make_shared<const std::vector<std::vector<Point2D>>>(
          std::vector<std::vector<Point2D>>{{{0, 0}, {1, 0}, {0, 1}}});
    for (auto& attribute : package.attributes) if (attribute.id == "refA") attribute.value_visible = !hidden;
    const auto library = to_symbol_library_ir(package);
    const auto& glyph = library.symbols.front();
    require((glyph.properties.front().hidden == true) == hidden && glyph.properties.front().effects->glyphs,
            "首源Reference的字形和显隐必须进入父原生字段");
    const auto tree = parse_s_expr_document(serialize_gsym(library));
    const auto units = children(one(tree.expressions.front(), "symbol"), "symbol");
    require(children(*units[0], "polyline").size() == (hidden ? 1U : 2U) &&
            children(*units[1], "polyline").size() == 1,
            "首源字形只沿用父字段既有投影，后续Reference字形不另行复制");
  }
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
  for (const auto& unit : model.units)
    require(unit.properties.empty(), "Reference与公共Value均不得生成子件静态副本");
  const auto result = convert(source());
  require(result.ok && diagnosed(result, "SUBPART_REFERENCE_NATIVE") &&
          !diagnosed(result, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "Reference应使用原生位号告警而非静态属性告警");
  const auto document = parse_s_expr_document(result.artifacts.front().content);
  const auto& symbol = one(document.expressions.front(), "symbol");
  require(!hidden(one(symbol, "pin_names")) && children(symbol, "pin_numbers").empty(),
          "混合显隐统一采用原生显示，不按文本位置隐藏标签");
  require(diagnosed(result, "PIN_LABEL_VISIBILITY_APPROXIMATED"), "混合显隐必须明确告警");
  std::set<std::string> keys;
  for (const auto* p : children(symbol, "property")) {
    if (starts_with(p->items[1].value, "DISA.Semantics/")) {
      require(hidden(one(*p, "effects")), "源信息属性须隐藏");
      continue;
    }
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
  const auto a = children(*units[0], "pin"), b = children(*units[1], "pin");
  require(one(*a[0], "name").items[1].value == "A1" && one(*a[1], "name").items[1].value == "HIDDEN_A2" &&
          one(*b[0], "name").items[1].value == "B1" && one(*b[0], "number").items[1].value == "11",
          "引脚标签和值必须保持原子件及原引脚归属");
  require(children(*units[0], "text").empty() && children(*units[1], "text").empty(),
          "每个部件都不能再输出Reference静态文字");
}
void property_boundaries() {
  for (const auto& visibility : {"", "true", "false"}) {
    auto xml = source();
    replace_field(xml, "<ID>refA</ID><ValueVisible>false</ValueVisible>", "<ID>refA</ID>" +
        (std::string(visibility).empty() ? "" : "<ValueVisible>" + std::string(visibility) + "</ValueVisible>"));
    const auto result = convert(xml);
    require(result.ok, "首源Reference的不同显隐仍可原生输出");
    const auto reference = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front().properties.front();
    require((reference.hidden == true) == (std::string(visibility) == "false"), "父Reference必须沿用首源显隐");
  }
  auto missing_first = source(true);
  erase_field(missing_first, "<Shapes>refA</Shapes>");
  const auto inherited = to_symbol_library_ir(parse_disa_symbol_package_xml(missing_first)).symbols.front();
  require(inherited.properties.front().value == "D?B" && inherited.properties.front().hidden != true &&
          inherited.properties.front().at->x == 20 && inherited.properties.front().at->y == 30 &&
          std::none_of(inherited.units.front().properties.begin(), inherited.units.front().properties.end(),
                       [](const auto& p) { return p.key == "Reference"; }),
          "首部件缺少位号时父字段沿用后续首源原值、显隐和位置");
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
          (!synthesized || property.key == "Reference" || property.key == "Footprint" || property.key == "Datasheet"), "补齐属性可见性错误");
    }
  }
}
void independent_reference_text() {
  auto xml = source();
  replace_field(xml, "<Shapes>shapeA</Shapes>", "<Shapes>shapeA</Shapes><Shapes>note</Shapes>");
  replace_field(xml, "<Shapes>shapeB</Shapes>", "<Shapes>shapeB</Shapes><Shapes>secondNote</Shapes>");
  replace_field(xml, "<ID>p1</ID>", "<ID>p1</ID><Attribute>extraRef</Attribute>");
  replace_field(xml, "</root>",
      "<Text2D><ID>noteText</ID><FontSize>1</FontSize><Text>D?A</Text></Text2D>"
      "<Text2D><ID>direct</ID><FontSize>1</FontSize><Text>D?A</Text></Text2D>"
      "<SymbolText><ID>note</ID><Text>noteText</Text></SymbolText>"
      "<SymbolText><ID>secondNote</ID><Text>direct</Text></SymbolText>"
      "<SymbolAttribute><ID>extraRef</ID><Key>Reference</Key><Value>D?A</Value><Text>noteText</Text></SymbolAttribute>"
      "</root>");
  for (const bool pin_only : {false, true}) {
    auto sample = xml;
    if (pin_only) {
      for (const auto& id : {"refA", "refB"}) erase_field(sample, "<Shapes>" + std::string(id) + "</Shapes>");
    }
    const auto result = convert(sample);
    require(result.ok && diagnosed(result, "SUBPART_REFERENCE_NATIVE") != pin_only,
            "引脚附加属性不能被误判为符号原生Reference");
    const auto tree = parse_s_expr_document(result.artifacts.front().content);
    const auto units = children(one(tree.expressions.front(), "symbol"), "symbol");
    require(children(*units[0], "text").size() == 2 && children(*units[1], "text").size() == 1,
            "同文SymbolText、Text2D和引脚附加属性必须保留，只有部件Reference静态副本被移除");
    for (const auto* unit : units) for (const auto* text : children(*unit, "text"))
      require(text->items[1].value == "D?A" && !hidden(one(*text, "effects")), "普通同文文字必须保持原值和显隐");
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
  for (const auto& entry : {std::pair{"SLANTED", "450"}}) {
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
    require(result.ok && diagnosed(result, "PIN_LABEL_POSITION_APPROXIMATED") &&
            diagnosed(result, "PIN_LABEL_VISIBILITY_APPROXIMATED"), "混合定位和显隐采用原生标签并明确告警");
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
  try { common_fields(); common_field_boundaries(); isolated_subparts(); property_boundaries(); independent_reference_text();
        text_angles(); label_boundaries(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
