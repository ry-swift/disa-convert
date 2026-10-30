#include "disa_symbol_geometry.hpp"
#include "disa_symbol_common.hpp"
#include "disa_text_effects.hpp"
#include "disa_geometry.hpp"

#include <unordered_map>
#include <unordered_set>

namespace disa_converter::detail {
namespace {
bool parent_property(std::string_view key) {
  return key == "Reference" || key == "Value" || key == "Footprint" || key == "Datasheet";
}
}  // namespace

void validate_symbol_fidelity(DisaSymbolPackage& package, const DisaSymbolMaps& maps) {
  for (const auto& text : package.texts) {
    if (text.glyphs) continue;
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
    if (text != maps.texts.end() && text->second->glyphs && text->second->text != attribute.value)
      package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
          "属性值与内嵌字形文本不一致，不能以另一文本的字形代替显示", "$.SymbolAttribute." + attribute.id));
  }
  std::unordered_set<std::string> pin_attributes;
  for (const auto& pin : package.pins) {
    pin_attributes.insert(pin.name_attribute_id);
    pin_attributes.insert(pin.number_attribute_id);
    if (pin.name.find('~') != std::string::npos)
      (void)project_disa_pin_name(pin.name, &package.diagnostics, "$.Pin." + pin.id + ".PinName");
  }
  for (const auto& symbol : package.symbols) {
    std::unordered_set<std::string> pins;
    for (const auto& subpart : symbol.subparts) for (const auto& ref : subpart.shapes)
      if (maps.pins.find(ref) != maps.pins.end()) pins.insert(ref);
    std::unordered_set<std::string> pin_attributes;
    for (const auto& id : pins) {
      pin_attributes.insert(maps.pins.at(id)->name_attribute_id);
      pin_attributes.insert(maps.pins.at(id)->number_attribute_id);
      pin_attributes.insert(maps.pins.at(id)->attributes.begin(), maps.pins.at(id)->attributes.end());
    }
    for (const auto& subpart : symbol.subparts) {
      std::unordered_set<std::string> keys;
      for (const auto& ref : subpart.shapes) {
        const auto attribute = maps.attributes.find(ref);
        if (attribute == maps.attributes.end()) continue;
        if (!keys.insert(attribute->second->key).second || pin_attributes.find(ref) != pin_attributes.end())
          package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
              "重复属性键或显式属性与引脚标签双重引用不能被静默去重",
              "$.Symbol." + symbol.id + ".SubPart." + subpart.name));
      }
    }
    for (const bool names : {true, false}) {
      bool hidden = false, positioned = false, unpositioned = false;
      for (const auto& pin : package.pins) {
        if (!pin.visible || (!symbol.subparts.empty() && pins.find(pin.id) == pins.end())) continue;
        if ((names ? pin.name : pin.number).empty()) continue;
        const auto attribute = maps.attributes.find(names ? pin.name_attribute_id : pin.number_attribute_id);
        if (attribute != maps.attributes.end() && !attribute->second->value_visible) { hidden = true; continue; }
        if (attribute != maps.attributes.end() && maps.texts.find(attribute->second->text) != maps.texts.end()) positioned = true;
        else unpositioned = true;
      }
      if (unpositioned && (hidden || positioned))
        package.diagnostics.push_back(disa_blocking("TARGET_SEMANTICS_UNCONFIRMED",
            "混合引脚标签布局或独立可见性不能用全局原生标签等价替代",
            "$.Symbol." + symbol.id + (names ? ".PinName" : ".PinNumber")));
    }
    if (symbol.subparts.size() <= 1) continue;
    std::unordered_map<std::string, std::string> values;
    for (const auto& subpart : symbol.subparts) for (const auto& ref : subpart.shapes) {
      if (pin_attributes.find(ref) != pin_attributes.end()) continue;
      const auto found = maps.attributes.find(ref);
      if (found == maps.attributes.end()) continue;
      const auto& attribute = *found->second;
      const auto [previous, inserted] = values.emplace(attribute.key, attribute.value);
      // 相同隐藏标准属性可提升；其余只保留各子件文字，明确编辑联动边界。
      if (!parent_property(attribute.key) || attribute.value_visible ||
          (!inserted && previous->second != attribute.value))
        package.diagnostics.push_back({"warning", "SUBPART_ATTRIBUTE_TEXT_STATIC",
            "子件属性按源位置和显隐保留为静态文字，不另存内部属性，专用编辑联动未实现: " + attribute.key,
            "$.Symbol." + symbol.id + ".SubPart." + subpart.name});
    }
  }
}
}  // namespace disa_converter::detail
