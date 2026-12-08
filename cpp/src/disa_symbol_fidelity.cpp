#include "disa_symbol_geometry.hpp"
#include "disa_symbol_common.hpp"
#include "disa_text_effects.hpp"
#include "disa_geometry.hpp"
#include "disa_symbol_defaults.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace disa_converter::detail {
namespace {
bool has_line_break(std::string_view value) {
  return value.find_first_of("\r\n\v\f") != value.npos || value.find("\xc2\x85") != value.npos ||
      value.find("\xe2\x80\xa8") != value.npos || value.find("\xe2\x80\xa9") != value.npos;
}
}  // namespace

void validate_symbol_fidelity(DisaSymbolPackage& package, const DisaSymbolMaps& maps) {
  const auto check_spacing = [&](const DisaSymbolTextRecord& text, std::string_view value, std::string path) {
    const auto font = maps.fonts.find(text.font_definition);
    // DISA 4001.11 §5.2.1 的行距是行间附加空白，单行不产生此几何项。
    if (font != maps.fonts.end() && font->second->line_space.value_or(0) > 0 && has_line_break(value))
      package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
          "非零 LineSpace 的多行文字尚无等价目标排版，不能按单行省略行距", std::move(path)));
  };
  std::unordered_set<std::string> graphic_texts;
  for (const auto& shape : package.symbol_texts) graphic_texts.insert(shape.text);
  for (const auto& symbol : package.symbols) for (const auto& part : symbol.subparts)
    for (const auto& reference : part.shapes)
      if (maps.texts.find(reference) != maps.texts.end()) graphic_texts.insert(reference);
  for (const auto& text : package.texts) {
    if (text.glyphs) continue;
    if (graphic_texts.count(text.id)) check_spacing(text, text.text, "$.Text2D." + text.id);
    const auto font = maps.fonts.find(text.font_definition);
    try {
      (void)project_disa_text_effects(text.font_size, font == maps.fonts.end() ? nullptr : font->second,
                                     text.font_size == 0.0);
    } catch (const GeometryPrecisionLimit& error) {
      package.diagnostics.push_back(disa_blocking("TARGET_PRECISION_LIMIT", error.what(), "$.Text2D." + text.id));
    } catch (const std::exception& error) {
      package.diagnostics.push_back(disa_blocking("INVALID_DISA_GEOMETRY",
          error.what(), "$.Text2D." + text.id));
    }
  }
  for (const auto& attribute : package.attributes) {
    const auto text = maps.texts.find(attribute.text);
    // 属性和引脚标签显示 Value，不能用共享 Text2D 的占位字符串判断行数。
    if (text != maps.texts.end() && !text->second->glyphs)
      check_spacing(*text->second, attribute.value, "$.SymbolAttribute." + attribute.id);
    if (text != maps.texts.end() && text->second->glyphs && text->second->text != attribute.value)
      package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
          "属性值与内嵌字形文本不一致，不能以另一文本的字形代替显示", "$.SymbolAttribute." + attribute.id));
  }
  for (const auto& pin : package.pins) {
    if (pin.name.find('~') != std::string::npos)
      (void)project_disa_pin_name(pin.name, &package.diagnostics, "$.Pin." + pin.id + ".PinName");
  }
  for (const auto& symbol : package.symbols) {
    const auto subparts = symbol_subparts(symbol, package);
    std::unordered_set<std::string> pins;
    bool uses_ground = false;
    for (const auto& subpart : subparts) for (const auto& ref : subpart.shapes)
      if (const auto pin = maps.pins.find(ref); pin != maps.pins.end()) {
        pins.insert(ref);
        uses_ground = uses_ground || pin->second->electrical_type == "Ground";
      }
    if (uses_ground) {
      const auto path = "$.Symbol." + symbol.id;
      if (symbol.purpose.empty() || symbol.purpose == "Component")
        package.diagnostics.push_back({"warning", "GSYM_GROUND_MAPPED_TO_POWER_IN",
            "可见 Ground 引脚按 power_in 输出，源类型见原DSYM。Genesis 接网和 ERC 待验", path});
      else
        package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
            "特殊用途符号的 Ground 引脚无已证实映射", path));
    }
    std::unordered_set<std::string> pin_attributes;
    for (const auto& id : pins) {
      pin_attributes.insert(maps.pins.at(id)->name_attribute_id);
      pin_attributes.insert(maps.pins.at(id)->number_attribute_id);
      pin_attributes.insert(maps.pins.at(id)->attributes.begin(), maps.pins.at(id)->attributes.end());
    }
    for (const auto& subpart : subparts) {
      std::unordered_set<std::string> keys;
      for (const auto& ref : subpart.shapes) {
        const auto attribute = maps.attributes.find(ref);
        if (attribute == maps.attributes.end()) continue;
        // 隐式部件也枚举所有引脚标签；只有显式双重引用才构成角色冲突。
        if (symbol.subparts.empty() && (pin_attributes.count(ref) || !parent_property(attribute->second->key))) continue;
        if (!keys.insert(attribute->second->key).second || pin_attributes.find(ref) != pin_attributes.end())
          package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
              "重复属性键或显式属性与引脚标签双重引用不能被静默去重",
              "$.Symbol." + symbol.id + ".SubPart." + subpart.name));
      }
    }
    const auto common = common_subpart_properties(symbol, maps);
    const auto selected = symbol_value(symbol, subparts, maps, pin_attributes);
    if (selected.field && selected.value != selected.field->value) {
      const auto text = maps.texts.find(selected.field->text);
      if (text != maps.texts.end()) {
        const auto path = "$.Symbol." + symbol.id + ".Value";
        check_spacing(*text->second, selected.value, path);
        if (text->second->glyphs && selected.field->value_visible && (subparts.size() == 1 || common.count("Value")))
          package.diagnostics.push_back({"warning", "GSYM_VALUE_FONT_APPROXIMATED",
              "Value取符号名称后保留源位置、字号和颜色，原文字的内嵌字形改用目标字体", path});
      }
    }
    for (const bool names : {true, false}) {
      bool hidden = false, visible = false, glyphs = false;
      for (const auto& pin : package.pins) {
        if (!pin.visible || (!symbol.subparts.empty() && pins.find(pin.id) == pins.end())) continue;
        if ((names ? pin.name : pin.number).empty()) continue;
        const auto attribute = maps.attributes.find(names ? pin.name_attribute_id : pin.number_attribute_id);
        if (attribute != maps.attributes.end() && !attribute->second->value_visible) hidden = true;
        else visible = true;
        if (attribute != maps.attributes.end()) {
          const auto text = maps.texts.find(attribute->second->text);
          glyphs = glyphs || (text != maps.texts.end() && text->second->glyphs);
        }
      }
      const auto path = "$.Symbol." + symbol.id + (names ? ".PinName" : ".PinNumber");
      if (hidden && visible)
        package.diagnostics.push_back({"warning", "PIN_LABEL_VISIBILITY_APPROXIMATED",
            "同类引脚标签包含不同显隐，原生全局开关统一显示；部分源隐藏标签可能显示。", path});
      if (glyphs)
        package.diagnostics.push_back({"warning", "PIN_LABEL_FONT_APPROXIMATED",
            "内嵌字形引脚标签保留属性值、字号和颜色，改用目标默认字体；源字形及排版效果未保留。", path});
    }
    if (symbol.subparts.size() <= 1) continue;
    std::unordered_map<std::string, std::string> values;
    bool has_reference = false;
    for (const auto& subpart : symbol.subparts) for (const auto& ref : subpart.shapes) {
      if (pin_attributes.find(ref) != pin_attributes.end()) continue;
      const auto found = maps.attributes.find(ref);
      if (found == maps.attributes.end()) continue;
      const auto& attribute = *found->second;
      if (attribute.key == "Reference") { has_reference = true; continue; }
      if (!parent_property(attribute.key) && !attribute.value_visible) continue;
      if (common.find(attribute.key) != common.end()) continue;
      const auto [previous, inserted] = values.emplace(attribute.key, attribute.value);
      // 未合并的其它属性继续逐部件显示，字体、显隐或值差异不能被公共字段覆盖。
      if (attribute.key == "Value" || !parent_property(attribute.key) || attribute.value_visible ||
          (!inserted && previous->second != attribute.value))
        package.diagnostics.push_back({"warning", "SUBPART_ATTRIBUTE_TEXT_STATIC",
            "子件属性按源位置和显隐保留为静态文字，省略编辑联动所需的源属性结构: " + attribute.key,
            "$.Symbol." + symbol.id + ".SubPart." + subpart.name});
    }
    if (has_reference)
      package.diagnostics.push_back({"warning", "SUBPART_REFERENCE_NATIVE",
          "多部件Reference仅输出原生字段，由首个源Reference决定值、位置、样式和显隐；"
          "其它部件独立位号、布局和显隐仅保存在源XML中；目标显示和自动编号待验。",
          "$.Symbol." + symbol.id});
  }
}
}  // namespace disa_converter::detail
