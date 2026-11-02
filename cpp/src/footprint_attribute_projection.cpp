#include "footprint_attribute_projection.hpp"

#include "disa_geometry.hpp"
#include "disa_text_effects.hpp"
#include "footprint_geometry.hpp"
#include "footprint_region_geometry.hpp"

#include <utility>

namespace disa_converter::detail {
std::optional<FootprintTextIR> project_footprint_attribute_text(
    const DisaFootprintAttributeRecord& attribute, const DisaTextRecord* source,
    const DisaFontDefinitionRecord* definition, FootprintIR& footprint,
    std::vector<FootprintDiagnostic>& diagnostics, std::size_t& projected_identity_bytes) {
  const auto reject = [&](std::string code, std::string message, std::string path) {
    diagnostics.push_back({"blocking", std::move(code), std::move(message), std::move(path)});
    return std::nullopt;
  };
  if (attribute.key_visible && (attribute.value_visible || !source || source->text.empty()))
    return reject("TARGET_SEMANTICS_UNCONFIRMED", "键名显示仅支持隐藏值且关联 Text2D 提供非空原文",
                  "$." + attribute.source_type + "." + attribute.id + ".KeyVisible");
  const bool visible = attribute.key_visible || attribute.value_visible;
  FootprintTextIR text{};
  text.id = attribute.text;
  text.source_stamp = stamp_or_stable_uuid(attribute.uuid, footprint.name, "text", attribute.id);
  text.kind = attribute.key;
  text.value = attribute.value;
  if (source) {
    if (source->uuid) text.source_stamp = source->uuid;
    if (attribute.key_visible)
      text.source_stamp = derived_stamp(text.source_stamp, "key-use|" + footprint.id + "|" +
          attribute.id + "|" + std::to_string(footprint.attributes.size()));
    text.value = source->text.empty() ? attribute.value : source->text;
    text.at = source->at;
    text.mirrored = source->mirrored;
    text.font_size = source->font_size.value_or(1.0);
    if (definition) text.align = definition->align.empty() ? "Center" : definition->align;
    try {
      if (source->glyphs) {
        if (!footprint_fill_layer(attribute.layer))
          return reject("TARGET_SEMANTICS_UNCONFIRMED", "此字形填充层尚无等价投影",
                        "$." + attribute.source_type + "." + attribute.id);
        text.effects = TextEffects{{}, {}, {}, source->glyphs};
        const auto bytes = attribute.id.size() * 3 + attribute.layer.size() * 2 +
            (text.source_stamp ? text.source_stamp->size() : 0) + 512;
        for (const auto& polygon : *source->glyphs) {
          const auto cost = bytes + polygon.size() * 256;
          if (cost > 128U * 1024U * 1024U - projected_identity_bytes)
            throw GeometryResourceLimit("字形投影复制超过128MiB预算");
          projected_identity_bytes += cost;
        }
        if (visible) for (const auto& polygon : *source->glyphs) {
          FootprintKeepoutIR glyph{};
          glyph.id = attribute.id;
          glyph.source_stamp = text.source_stamp;
          if (attribute.key_visible)
            glyph.source_stamp = derived_stamp(text.source_stamp, "glyph|" + std::to_string(footprint.keepouts.size()));
          glyph.layer = attribute.layer;
          glyph.outline = polygon;
          glyph.region_type = "Fill";
          glyph.source_type = attribute.source_type;
          footprint.keepouts.push_back(std::move(glyph));
        }
      } else {
        if (definition && numbered_footprint_font(definition->font_family) &&
            definition->line_space.value_or(0) != 0 && text.value.find_first_of("\r\n") != text.value.npos)
          return reject("TARGET_SEMANTICS_UNCONFIRMED", "数字字体的非零行距尚未校准多行排版",
                        "$.Text2D." + text.id);
        text.effects = project_disa_text_effects(source->font_size, definition,
            text.font_size == 0 ? !visible : source->hidden_attribute_only, true);
      }
      if (text.font_size > 0 && text.effects && text.effects->font) {
        const auto& font_style = *text.effects->font;
        const bool collapsed = (font_style.size && (quantize_s_expr_decimal(font_style.size->x) == 0 ||
            quantize_s_expr_decimal(font_style.size->y) == 0)) ||
            (font_style.thickness && quantize_s_expr_decimal(*font_style.thickness) == 0);
        if (collapsed) diagnostics.push_back({"warning", "DISA_HIDDEN_FONT_QUANTIZED",
            "全部消费者均为隐藏属性，显示尺寸按目标精度量化；原始字号、宽比与字重由语义属性保留", "$.Text2D." + text.id});
      }
    } catch (const GeometryResourceLimit& error) {
      return reject("RESOURCE_LIMIT_EXCEEDED", error.what(), "$.Text2D." + text.id);
    } catch (const GeometryPrecisionLimit& error) {
      return reject("TARGET_PRECISION_LIMIT", error.what(), "$.Text2D." + text.id);
    } catch (const std::exception& error) {
      return reject("INVALID_DISA_GEOMETRY", error.what(), "$.Text2D." + text.id);
    }
  }
  text.hidden = !visible || (text.effects && text.effects->glyphs);
  return text;
}
}  // namespace disa_converter::detail
