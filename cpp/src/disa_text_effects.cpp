#include "disa_converter/string_utils.hpp"
#include "disa_text_effects.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace disa_converter::detail {
namespace {
void validate_dimension(double value, bool hidden) {
  if (value < 0 || (!hidden && value == 0)) throw std::invalid_argument("字体尺寸必须是有限正数");
  if (!std::isfinite(value) || !std::isfinite(value * kSExprDecimalScale) ||
      (!hidden && quantize_s_expr_decimal(value) <= 0))
    throw GeometryPrecisionLimit("字体尺寸或线粗不能在目标六位小数精度内保留");
}
}  // namespace

bool supported_text_align(std::string_view align) {
  static constexpr std::array values{"Center", "CenterLeft", "CenterRight", "TopLeft", "TopCenter",
                                     "TopRight", "BottomLeft", "BottomCenter", "BottomRight"};
  return align.empty() || std::find(values.begin(), values.end(), align) != values.end();
}

bool numbered_footprint_font(std::string_view family) {
  return !family.empty() && family.find_first_not_of('0') != family.npos &&
      std::all_of(family.begin(), family.end(), [](char ch) { return ch >= '0' && ch <= '9'; });
}

bool stroke_font_weight(std::string_view family, double weight, bool footprint) {
  if (!std::isfinite(weight) || weight <= 0) return false;
  // 标准的0～0.2只是常见比例；来源DEFAULT按描边字体处理，实际线粗仍受尺寸和精度门禁约束。
  if (footprint && family == "DEFAULT") return true;
  return footprint && numbered_footprint_font(family) ? weight < 1 :
      (family.empty() || family == "default") && weight <= 0.2;
}

std::optional<TextEffects> project_disa_text_effects(std::optional<double> size,
                                                    const DisaFontDefinitionRecord* definition,
                                                    bool hidden_dimensions, bool footprint) {
  TextEffects effects;
  TextEffects::Font font;
  if (size) {
    validate_dimension(*size, hidden_dimensions);
    font.size = Point2D{*size, *size};
  }
  if (definition) {
    const auto& align = definition->align;
    if (!supported_text_align(align)) throw std::runtime_error("文字对齐方式无原生映射");
    if (ends_with(align, "Left")) effects.justify.push_back("left");
    if (ends_with(align, "Right")) effects.justify.push_back("right");
    if (starts_with(align, "Top")) effects.justify.push_back("top");
    if (starts_with(align, "Bottom")) effects.justify.push_back("bottom");
    if (definition->width) {
      if (!std::isfinite(*definition->width) || *definition->width < 0)
        throw std::runtime_error("字体字符宽比必须为有限非负数");
      if (*definition->width > 0) {
        if (!size) throw std::invalid_argument("字体字符宽比需要明确的正 FontSize");
        const auto width = *size * *definition->width;
        validate_dimension(width, hidden_dimensions);
        // 原生 size 的顺序是 HEIGHT WIDTH，与几何 Point2D 的坐标含义无关。
        font.size->y = width;
      }
    }
    const auto& family = definition->font_family;
    const bool numbered = footprint && numbered_footprint_font(family);
    if (!numbered && !(footprint && family == "DEFAULT") && !family.empty() && family != "default") font.face = family;
    if (numbered) {
      if (!size) throw std::invalid_argument("封装数字字体需要明确的 FontSize");
      const auto spacing = [&](std::optional<double> ratio) {
        const auto value = ratio.value_or(0);
        if (!std::isfinite(value) || value < 0)
          throw std::invalid_argument("字体间距比例必须为有限非负数");
        const auto mm = value * *size;
        if (value > 0) {
          if (*size > 0 && mm == 0) throw GeometryPrecisionLimit("字体间距乘积下溢为零");
          validate_dimension(mm, *size == 0 && hidden_dimensions);
        }
        return mm;
      };
      font.char_space_mm = spacing(definition->char_space);
      font.line_space_mm = spacing(definition->line_space);
      // line_spacing 使用百万分之一毫米整数，不能越过 double 可精确表达的整数范围。
      if (*font.line_space_mm * kSExprDecimalScale > 9007199254740991.0)
        throw GeometryPrecisionLimit("字体行距超过目标整数精度范围");
    }
    if (definition->italic == true) font.italic = true;
    if (definition->weight) {
      const auto weight = *definition->weight;
      const bool stroke_ratio = stroke_font_weight(family, weight, footprint);
      if (stroke_ratio) {
        if (!size) throw std::invalid_argument("描边字体的比例字重需要明确的正 FontSize");
        font.thickness = *size * weight;
        if (*size > 0 && *font.thickness == 0) throw GeometryPrecisionLimit("字体线粗乘积下溢为零");
        validate_dimension(*font.thickness, hidden_dimensions);
      } else if (weight == 700) font.bold = true;
      else if (!std::isfinite(weight) || (weight != 0 && weight != 400))
        throw std::runtime_error("字体字重无已支持的等价表达");
    }
  }
  if (font.size || font.bold || font.italic || font.face || font.thickness) effects.font = std::move(font);
  return effects.font || !effects.justify.empty() ? std::optional<TextEffects>(std::move(effects)) : std::nullopt;
}
}  // namespace disa_converter::detail
