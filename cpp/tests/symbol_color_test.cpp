#include "disa_converter/converter.hpp"
#include "disa_converter/disa.hpp"
#include "disa_converter/sexpr.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace disa_converter;
void require(bool condition, const char* message) {
  if (!condition) throw std::runtime_error(message);
}
bool headed(const SExprNode& node, std::string_view head) {
  return node.is_list() && !node.items.empty() && node.items.front().value == head;
}
const SExprNode* child(const SExprNode& node, std::string_view head) {
  const auto found = std::find_if(node.items.begin(), node.items.end(), [&](const auto& item) {
    return headed(item, head);
  });
  return found == node.items.end() ? nullptr : &*found;
}
const SExprNode* find(const SExprNode& node, std::string_view head, std::string_view value = {}) {
  if (!node.is_list()) return nullptr;
  if (headed(node, head) && (value.empty() || (node.items.size() > 1 && node.items[1].value == value))) return &node;
  for (const auto& item : node.items) if (const auto* match = find(item, head, value)) return match;
  return nullptr;
}
const SExprNode* font_color(const SExprNode& text) {
  const auto* effects = child(text, "effects");
  const auto* font = effects ? child(*effects, "font") : nullptr;
  require(!effects || !child(*effects, "color"), "文字颜色必须放在 font 内");
  return font ? child(*font, "color") : nullptr;
}
void require_rgba(const SExprNode* color, const std::array<double, 4>& expected) {
  require(color && color->items.size() == 5, "文字必须保留四个 RGBA 分量");
  const bool transparent = expected[3] == 0;
  for (std::size_t i = 0; i < expected.size(); ++i) {
    if (transparent && i != 3) continue;
    require(std::abs(std::stod(color->items[i + 1].value) - expected[i]) <= 0.00005,
            "RGBA 数值改变或透明度丢失");
  }
  require(!transparent || color->items[1].value != "0" || color->items[2].value != "0" || color->items[3].value != "0",
          "全透明颜色不能被编码成主题色哨兵");
}
void require_color(const SExprNode* text, const std::array<double, 4>& expected) {
  require(text != nullptr, "缺少源文字对应的目标节点");
  require_rgba(font_color(*text), expected);
}
std::string source(std::string color = "11223380", bool multi_unit = false) {
  return "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Text2D><ID>shared</ID><FontSize>1</FontSize><OriginPoint><X>1</X><Y>2</Y></OriginPoint>"
      "<Text>SHARED</Text></Text2D>"
      "<SymbolText><ID>red</ID><Text>shared</Text><FillColor>FF000080</FillColor></SymbolText>"
      "<SymbolText><ID>green</ID><Text>shared</Text><FillColor>00FF00FF</FillColor></SymbolText>"
      "<SymbolText><ID>plain</ID><Text>shared</Text></SymbolText>"
      "<SymbolAttribute><ID>note</ID><Key>" + (multi_unit ? std::string("Reference") : std::string("Note")) +
      "</Key><Value>NOTE</Value><Text>shared</Text>" + (multi_unit ? "<ValueVisible>false</ValueVisible>" : "") +
      "<FillColor>" + color + "</FillColor></SymbolAttribute>"
      "<SymbolAttribute><ID>hidden</ID><Key>Datasheet</Key><Value>HIDDEN</Value><Text>shared</Text>"
      "<ValueVisible>false</ValueVisible><FillColor>00000000</FillColor></SymbolAttribute>"
      "<Symbol><ID>symbol</ID><Name>colors</Name><SubPart><Name>1</Name>"
      "<Shapes>red</Shapes><Shapes>green</Shapes><Shapes>plain</Shapes><Shapes>note</Shapes>" +
      (multi_unit ? "" : "<Shapes>hidden</Shapes>") + "</SubPart>" +
      (multi_unit ? "<SubPart><Name>2</Name><Shapes>green</Shapes><Shapes>note</Shapes></SubPart>" : "") +
      "</Symbol></root>";
}
CliResult convert(const std::string& xml) {
  ConversionRequest request{};
  request.input_name = "color.dsym";
  request.input_format = "disa-xml-dsym";
  return run_conversion(request, xml);
}
SExprNode output(const CliResult& result) {
  std::string details;
  for (const auto& diagnostic : result.diagnostics) details += diagnostic.code + ":" + diagnostic.message + "\n";
  if (!result.ok || result.artifacts.size() != 1) throw std::runtime_error(details);
  return parse_s_expr_document(result.artifacts.front().content).expressions.front();
}
void role_colors_do_not_modify_shared_text() {
  const auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(source()));
  for (const auto& unit : library.symbols.at(0).units)
    for (const auto& graphic : unit.graphics)
      require(graphic.source_type == "SymbolText", "共享 Text2D 的三个用途必须保留 SymbolText 来源角色");
  const auto root = output(convert(source()));
  const auto* symbol = find(root, "symbol", "colors");
  require(symbol != nullptr, "缺少转换后的符号");
  require_color(find(*symbol, "text", "NOTE"), {17, 34, 51, 128.0 / 255.0});
  const auto* hidden = find(*symbol, "property", "Datasheet");
  require_color(hidden, {0, 0, 0, 0});
  const auto* hidden_effects = child(*hidden, "effects");
  require(hidden_effects && std::any_of(hidden_effects->items.begin(), hidden_effects->items.end(),
      [](const auto& item) { return item.is_atom() && item.value == "hide"; }),
      "透明属性仍须保留 ValueVisible=false");
  std::vector<const SExprNode*> texts;
  for (const auto& unit : symbol->items) {
    if (!headed(unit, "symbol")) continue;
    for (const auto& item : unit.items)
      if (headed(item, "text") && item.items.at(1).value == "SHARED") texts.push_back(&item);
  }
  require(texts.size() == 3, "角色复用测试应保留三个独立文字对象");
  require_color(texts[0], {255, 0, 0, 128.0 / 255.0});
  require_color(texts[1], {0, 255, 0, 1});
  require(font_color(*texts[2]) == nullptr, "共享 Text2D 的未着色 SymbolText 不能继承其它角色颜色");
  require(!font_color(*find(*symbol, "property", "Reference")), "补齐的默认属性不能继承其它属性颜色");
}
void shared_hidden_standard_attribute_keeps_color() {
  const auto root = output(convert(source("11223340", true)));
  const auto* symbol = find(root, "symbol", "colors");
  require(symbol != nullptr, "缺少多单元符号");
  require_color(find(*symbol, "property", "Reference"), {17, 34, 51, 64.0 / 255.0});
}
void positioned_pin_attributes_keep_independent_colors() {
  const auto root = output(convert(
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Text2D><ID>shared</ID><FontSize>1</FontSize><Text>BASE</Text>"
      "<OriginPoint><X>1</X><Y>2</Y></OriginPoint></Text2D>"
      "<SymbolAttribute><ID>name</ID><Key>PinName</Key><Value>PINNAME</Value><Text>shared</Text>"
      "<FillColor>D15408CC</FillColor></SymbolAttribute>"
      "<SymbolAttribute><ID>number</ID><Key>PinNumber</Key><Value>42</Value><Text>shared</Text>"
      "<FillColor>0A64F2FF</FillColor></SymbolAttribute>"
      "<Pin><ID>pin</ID><PinName>name</PinName><PinNumber>number</PinNumber><PinLength>1</PinLength>"
      "<ElectricalType>Power</ElectricalType><Location><X>0</X><Y>0</Y></Location><Rotation>0</Rotation></Pin>"
      "<Symbol><ID>symbol</ID><Name>pin-colors</Name><SubPart><Name>1</Name><Shapes>pin</Shapes>"
      "</SubPart></Symbol></root>"));
  require_color(find(root, "name", "PINNAME"), {209, 84, 8, 0.8});
  require_color(find(root, "number", "42"), {10, 100, 242, 1});
  require(find(root, "text") == nullptr, "颜色必须随引脚标签保存，不能复制独立文字");
  const auto* pin = find(root, "pin");
  require(pin && std::none_of(pin->items.begin(), pin->items.end(), [](const auto& item) {
    return item.is_atom() && item.value == "hide";
  }), "属性文字颜色不能隐藏或替换电气引脚本体");
}
void transparent_black_preserves_visibility_and_source_rgba() {
  const auto xml = source("00000000");
  const auto library = to_symbol_library_ir(parse_disa_symbol_package_xml(xml));
  const auto& properties = library.symbols.at(0).units.at(0).properties;
  const auto note = std::find_if(properties.begin(), properties.end(), [](const auto& property) {
    return property.key == "Note";
  });
  require(note != properties.end() && note->effects && note->effects->font &&
          note->effects->font->color == std::vector<double>({0, 0, 0, 0}), "IR 必须保留原始透明黑 RGBA");
  const auto root = output(convert(xml));
  const auto* note_text = find(root, "text", "NOTE");
  require_color(note_text, {0, 0, 0, 0});
  const auto* effects = child(*note_text, "effects");
  require(effects && std::none_of(effects->items.begin(), effects->items.end(), [](const auto& item) {
    return item.is_atom() && item.value == "hide";
  }), "透明度不能改写独立的属性可见性");
  const auto opaque = output(convert(source("000000FF")));
  require_color(find(opaque, "text", "NOTE"), {0, 0, 0, 1});
}
void hidden_stroke_does_not_restore_theme_color() {
  const auto root = output(convert(
      "<root xmlns=\"http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage\">"
      "<Circle2D><ID>circle</ID><Radius>1</Radius></Circle2D>"
      "<SymbolShape><ID>shape</ID><Shape>circle</Shape><LineVisible>false</LineVisible>"
      "<LineColor>AA0000FF</LineColor><FillStyle>Solid</FillStyle><FillColor>112233FF</FillColor></SymbolShape>"
      "<Symbol><ID>symbol</ID><Name>stroke-colors</Name><SubPart><Name>1</Name><Shapes>shape</Shapes>"
      "</SubPart></Symbol></root>"));
  const auto* circle = find(root, "circle");
  require(circle != nullptr, "隐藏轮廓不能同时丢掉可见填充");
  const auto* stroke = child(*circle, "stroke");
  const auto* fill = child(*circle, "fill");
  require(stroke && fill, "轮廓与填充应分别导出");
  require_rgba(child(*stroke, "color"), {0, 0, 0, 0});
  require_rgba(child(*fill, "color"), {17, 34, 51, 1});
}
void malformed_rgba_remains_blocked() {
  const auto result = convert(source("ZZ2233FF"));
  require(!result.ok && result.artifacts.empty(), "非法 RGBA 不能产生伪颜色产物");
}
}
int main() {
  try {
    role_colors_do_not_modify_shared_text();
    shared_hidden_standard_attribute_keeps_color();
    positioned_pin_attributes_keep_independent_colors();
    transparent_black_preserves_visibility_and_source_rgba();
    hidden_stroke_does_not_restore_theme_color();
    malformed_rgba_remains_blocked();
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  std::cout << "符号文字与属性 RGBA 测试通过\n";
  return 0;
}
