#include "gftp_text_blocks.hpp"

#include "disa_geometry.hpp"
#include "disa_semantic_properties.hpp"
#include "disa_text_effects.hpp"
#include "gftp_exporter_helpers.hpp"

#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>

namespace disa_converter::detail {
namespace {
double block_dimension(double value, bool allow_collapse) {
  if (!std::isfinite(value) || value < 0)
    throw std::runtime_error("文字块尺寸与间距必须为有限非负数");
  if (!std::isfinite(value * kSExprDecimalScale))
    throw GeometryPrecisionLimit("文字块数值超过目标精度范围");
  const auto rounded = quantize_s_expr_decimal(value);
  if (!allow_collapse && value > 0 && rounded == 0)
    throw GeometryPrecisionLimit("文字块尺寸或间距量化为零");
  return rounded;
}

SExprNode line_spacing_atom(double millimeters) {
  const auto units = std::round(millimeters * kSExprDecimalScale);
  // 双精度整数安全范围内转换，避免先溢出再截断行距。
  if (!std::isfinite(units) || units < 0 || units > 9007199254740991.0)
    throw GeometryPrecisionLimit("文字块行距超出可精确表示的整数范围");
  return atom(std::to_string(static_cast<std::uint64_t>(units)), SExprAtomType::Number);
}
}  // namespace

void GftpTextBlocks::append_effects(std::vector<SExprNode>& text_items, const FootprintTextIR& text) {
  const double size = text.font_size > 0.0 ? text.font_size : 1.0;
  DisaFontDefinitionRecord fallback{};
  fallback.align = text.align;
  const auto projected = text.effects ? text.effects : project_disa_text_effects(size, &fallback);
  const auto font = projected && projected->font ? *projected->font : TextEffects::Font{};
  const auto dimensions = font.size.value_or(Point2D{size, size});
  std::optional<SExprNode> line_spacing;
  if (font.char_space_mm || font.line_space_mm) {
    if (!font.char_space_mm || !font.line_space_mm)
      throw std::runtime_error("文字块必须同时提供字距和行距");
    const Dimensions key{block_dimension(dimensions.x, text.hidden), block_dimension(dimensions.y, text.hidden),
                         block_dimension(font.thickness.value_or(0.15), text.hidden),
                         block_dimension(*font.char_space_mm, false), block_dimension(*font.line_space_mm, false)};
    line_spacing = line_spacing_atom(key[4]);
    const auto [found, inserted] = indices_.emplace(key, blocks_.size() + 1);
    if (inserted) blocks_.push_back(key);
    text_items.push_back(list({symbol_atom("textblk"), number_atom(static_cast<double>(found->second))}));
  }
  std::vector<SExprNode> fields{symbol_atom("font"),
      list({symbol_atom("size"), number_atom(dimensions.x), number_atom(dimensions.y)}),
      list({symbol_atom("thickness"), number_atom(font.thickness.value_or(0.15))})};
  if (font.bold) fields.push_back(list({symbol_atom("bold"), symbol_atom(*font.bold ? "yes" : "no")}));
  if (font.italic) fields.push_back(list({symbol_atom("italic"), symbol_atom(*font.italic ? "yes" : "no")}));
  if (font.face) fields.push_back(list({symbol_atom("face"), string_atom(*font.face)}));
  if (line_spacing) fields.push_back(list({symbol_atom("line_spacing"), std::move(*line_spacing)}));
  auto effects = list({symbol_atom("effects"), list(std::move(fields))});
  if (projected && !projected->justify.empty()) {
    std::vector<SExprNode> justify{symbol_atom("justify")};
    for (const auto& align : projected->justify) justify.push_back(symbol_atom(align));
    effects.items.push_back(list(std::move(justify)));
  }
  text_items.push_back(std::move(effects));
}

void GftpTextBlocks::append_settings(std::vector<SExprNode>& root) const {
  if (blocks_.empty()) return;
  std::vector<SExprNode> settings{symbol_atom("textblksettings"),
      list({symbol_atom("justification"), number_atom(0)}),
      list({symbol_atom("parameterblock"), number_atom(1)}),
      list({symbol_atom("parametername"), number_atom(-1)}),
      list({symbol_atom("textmarkersize"), number_atom(50)})};
  std::size_t budget = 256U * 1024U * 1024U;
  for (std::size_t index = 0; index < blocks_.size(); ++index) {
    const auto& dimensions = blocks_[index];
    auto setting = list({symbol_atom("textsetupsetting"),
        list({symbol_atom("textblk"), number_atom(static_cast<double>(index + 1))}),
        list({symbol_atom("textwidth"), number_atom(dimensions[1])}),
        list({symbol_atom("textheight"), number_atom(dimensions[0])}),
        list({symbol_atom("textlinespace"), number_atom(dimensions[4])}),
        list({symbol_atom("textphotowidth"), number_atom(dimensions[2])}),
        list({symbol_atom("textcharspace"), number_atom(dimensions[3])}),
        list({symbol_atom("textname"), number_atom(-1)})});
    consume_native_output_budget(setting, budget);
    settings.push_back(std::move(setting));
  }
  root.push_back(list(std::move(settings)));
}
}  // namespace disa_converter::detail
