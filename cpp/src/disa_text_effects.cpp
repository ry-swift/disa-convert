#include "disa_text_effects.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace disa_converter::detail {
namespace {
void validate_dimension(double value) {
  if (value <= 0) throw std::invalid_argument("字体尺寸必须是有限正数");
  if (!std::isfinite(value) || !std::isfinite(value * kSExprDecimalScale) || quantize_s_expr_decimal(value) <= 0)
    throw GeometryPrecisionLimit("字体尺寸或线粗不能在目标六位小数精度内保留");
}
}  // namespace

bool supported_text_align(std::string_view align) {
  static constexpr std::array values{"Center", "CenterLeft", "CenterRight", "TopLeft", "TopCenter",
                                     "TopRight", "BottomLeft", "BottomCenter", "BottomRight"};
  return align.empty() || std::find(values.begin(), values.end(), align) != values.end();
}

std::optional<TextEffects> project_disa_text_effects(std::optional<double> size,
                                                    const DisaFontDefinitionRecord* definition,
                                                    bool hidden_zero_size) {
  TextEffects effects;
  TextEffects::Font font;
  if (size) {
    if (!(hidden_zero_size && *size == 0)) validate_dimension(*size);
    font.size = Point2D{*size, *size};
  }
  if (definition) {
    const auto& align = definition->align;
    if (!supported_text_align(align)) throw std::runtime_error("文字对齐方式无原生映射");
    if (align.ends_with("Left")) effects.justify.push_back("left");
    if (align.ends_with("Right")) effects.justify.push_back("right");
    if (align.starts_with("Top")) effects.justify.push_back("top");
    if (align.starts_with("Bottom")) effects.justify.push_back("bottom");
    if (definition->width) {
      if (!std::isfinite(*definition->width) || *definition->width < 0)
        throw std::runtime_error("字体字符宽比必须为有限非负数");
      if (*definition->width > 0) {
        if (!size) throw std::invalid_argument("字体字符宽比需要明确的正 FontSize");
        const auto width = *size * *definition->width;
        if (!(hidden_zero_size && width == 0)) validate_dimension(width);
        // 原生 size 的顺序是 HEIGHT WIDTH，与几何 Point2D 的坐标含义无关。
        font.size->y = width;
      }
    }
    const auto& family = definition->font_family;
    if (!family.empty() && family != "default") font.face = family;
    if (definition->italic == true) font.italic = true;
    if (definition->weight) {
      const auto weight = *definition->weight;
      const bool stroke_ratio = (family.empty() || family == "default") && weight > 0 && weight <= 0.2;
      if (stroke_ratio) {
        if (!size) throw std::invalid_argument("描边字体的比例字重需要明确的正 FontSize");
        font.thickness = *size * weight;
        if (!(hidden_zero_size && *font.thickness == 0)) validate_dimension(*font.thickness);
      } else if (weight == 700) font.bold = true;
      else if (!std::isfinite(weight) || (weight != 0 && weight != 400))
        throw std::runtime_error("字体字重无已支持的等价表达");
    }
  }
  if (font.size || font.bold || font.italic || font.face || font.thickness) effects.font = std::move(font);
  return effects.font || !effects.justify.empty() ? std::optional<TextEffects>(std::move(effects)) : std::nullopt;
}
}  // namespace disa_converter::detail
