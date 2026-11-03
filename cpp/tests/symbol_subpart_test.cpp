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
  require(reference.key == "Reference" && reference.value == "D?A" && reference.hidden == true,
          "父位号必须保留首原值并隐藏，不能裁剪为公共前缀");
  const auto value = std::find_if(model.properties.begin(), model.properties.end(),
                                [](const auto& p) { return p.key == "Value"; });
  require(value != model.properties.end() && value->value == "A_VALUE" && value->hidden != true &&
          value->at->x == 2 && value->effects->font->size->x == 1.5, "Value公共字段行为必须保持");
  for (std::size_t index = 0; index < model.units.size(); ++index) {
    const auto& unit = model.units[index];
    const auto p = std::find_if(unit.properties.begin(), unit.properties.end(),
                              [](const auto& property) { return property.key == "Reference"; });
    require(p != unit.properties.end() && p->value == (index == 0 ? "D?A" : "D?B") && p->hidden != true,
            "Reference必须保留各自部件原值与显隐");
    require(p->at->x == (index == 0 ? 2 : 20) && p->at->y == (index == 0 ? 3 : 30) &&
            p->at->rotation == (index == 0 ? 90 : 0) && p->effects->font->size->x == 1.2,
            "Reference必须保留各自位置、角度和字号");
    require(std::none_of(unit.properties.begin(), unit.properties.end(),
                        [](const auto& property) { return property.key == "Value"; }), "公共Value不得重复显示");
  }
  for (const auto& unit : model.units) for (const auto& pin : unit.pins)
    require(pin.name_effects->font->size->x == 1 && pin.number_effects->font->size->x == 1,
            "字段去重不得改变引脚字号");
  auto missing = source();
  for (const auto& id : {"refA", "refB"}) erase_field(missing, "<Shapes>" + std::string(id) + "</Shapes>");
  const auto empty = to_symbol_library_ir(parse_disa_symbol_package_xml(missing)).symbols.front().properties.front();
  require(empty.key == "Reference" && empty.value.empty() && empty.hidden == true, "缺失位号必须为空且隐藏");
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
    require(result.ok && diagnosed(result, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "不兼容部件字段必须保留并告警");
    const auto model = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front();
    require(model.properties.front().value == "D?A" && model.properties.front().hidden == true,
            "冲突不能覆盖或截断源字段");
    require(std::any_of(model.units.front().properties.begin(), model.units.front().properties.end(),
                        [](const auto& p) { return p.key == "Reference" && p.value == "D?A"; }),
            "回退必须保留部件原字段");
  }
  for (const auto& value : {"", "DATA", "D?AX", "D?A"}) for (const bool hidden_b : {false, true}) {
    auto xml = base;
    for (const auto& original : {"D?A", "D?B"})
      replace_field(xml, "<Value>" + std::string(original) + "</Value>", "<Value>" + std::string(value) + "</Value>");
    if (hidden_b) replace_field(xml, "<ID>refB</ID>", "<ID>refB</ID><ValueVisible>false</ValueVisible>");
    const auto model = to_symbol_library_ir(parse_disa_symbol_package_xml(xml)).symbols.front();
    require(model.properties.front().value == value && model.properties.front().hidden == true,
            "相同源位号的父副本必须原样保留并隐藏");
    for (std::size_t index = 0; index < model.units.size(); ++index) {
      const auto& properties = model.units[index].properties;
      const auto p = std::find_if(properties.begin(), properties.end(),
                                [](const auto& property) { return property.key == "Reference"; });
      require(p != properties.end() && p->value == value && (p->hidden == true) == (index == 1 && hidden_b) &&
              p->at->x == (index == 0 ? 2 : 20) && p->at->y == (index == 0 ? 3 : 30),
              "相同源位号仍须保留各部件的原值、坐标和显隐");
    }
  }
  auto package = parse_disa_symbol_package_xml(base);
  for (auto& text : package.texts) if (text.id == "refBt")
    text.glyphs = std::make_shared<const std::vector<std::vector<Point2D>>>(
        std::vector<std::vector<Point2D>>{{{0, 0}, {1, 0}, {0, 1}}});
  const auto glyph = to_symbol_library_ir(package).symbols.front();
  const auto retained = std::find_if(glyph.units[1].properties.begin(), glyph.units[1].properties.end(),
                                    [](const auto& p) { return p.key == "Reference"; });
  require(glyph.properties.front().hidden == true && retained != glyph.units[1].properties.end() &&
          retained->value == "D?B" && retained->effects && retained->effects->glyphs,
          "内嵌字形必须保留原子件归属");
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
    require(unit.properties.size() == 1 && unit.properties.front().key == "Reference" &&
            unit.properties.front().value == "D?A" && unit.properties.front().hidden == true,
            "相同隐藏Reference仍须逐部件保留，Value继续共用");
  const auto result = convert(source());
  require(result.ok && diagnosed(result, "SUBPART_ATTRIBUTE_TEXT_STATIC"), "相同Reference静态保留必须告警");
  const auto document = parse_s_expr_document(result.artifacts.front().content);
  const auto& symbol = one(document.expressions.front(), "symbol");
  require(!hidden(one(symbol, "pin_names")) && children(symbol, "pin_numbers").empty(),
          "混合显隐统一采用原生显示，不按文本位置隐藏标签");
  require(diagnosed(result, "PIN_LABEL_VISIBILITY_APPROXIMATED"), "混合显隐必须明确告警");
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
  const auto a = children(*units[0], "pin"), b = children(*units[1], "pin");
  require(one(*a[0], "name").items[1].value == "A1" && one(*a[1], "name").items[1].value == "HIDDEN_A2" &&
          one(*b[0], "name").items[1].value == "B1" && one(*b[0], "number").items[1].value == "11",
          "引脚标签和值必须保持原子件及原引脚归属");
  for (const auto* u : units) for (const auto* t : children(*u, "text"))
    require(t->items[1].value == "D?A" && hidden(one(*t, "effects")), "仅保留原隐藏位号，不添加引脚标签文字");
  require(children(*units[0], "text").size() == 1 && children(*units[1], "text").size() == 1,
          "每个部件必须恰好保留一份源Reference");
}
void property_boundaries() {
  for (const auto& visibility : {"", "true", "false"}) {
    auto xml = source();
    replace_field(xml, "<ID>refA</ID><ValueVisible>false</ValueVisible>", "<ID>refA</ID>" +
        (std::string(visibility).empty() ? "" : "<ValueVisible>" + std::string(visibility) + "</ValueVisible>"));
    const auto result = convert(xml);
    require(result.ok, "可见子件属性保留在各自子件，不再阻断库文件转换");
  }
  auto missing_first = source(true);
  erase_field(missing_first, "<Shapes>refA</Shapes>");
  const auto inherited = to_symbol_library_ir(parse_disa_symbol_package_xml(missing_first)).symbols.front();
  require(inherited.properties.front().value == "D?B" && inherited.properties.front().hidden == true &&
          std::none_of(inherited.units.front().properties.begin(), inherited.units.front().properties.end(),
                       [](const auto& p) { return p.key == "Reference"; }),
          "首部件缺少位号时父字段取后续首原值，不能向缺失部件补位号");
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
  try { common_fields(); common_field_boundaries(); isolated_subparts(); property_boundaries(); text_angles(); label_boundaries(); }
  catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
  return 0;
}
