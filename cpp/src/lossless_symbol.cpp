#include "kicad_interop/symbol.hpp"

#include <string>

namespace kicad_interop {
namespace {

bool is_supported_lossless_format(std::string_view format_id) {
  return format_id == "kicad-symbol-lib" || format_id == "gsch-symbol-lib";
}

void clear_property_hide_markers(SymbolLibraryIR& library) {
  for (auto& symbol : library.symbols) {
    for (auto& property : symbol.properties) {
      property.hidden.reset();
      if (property.effects) property.effects->hidden.reset();
    }
  }
}

}  // namespace

LosslessSemanticSource make_lossless_source(std::string_view format_id, std::string_view source) {
  return {
      .schema_version = "1.0",
      .format_id = std::string(format_id),
      .content = std::string(source),
  };
}

std::optional<SymbolLibraryIR> ir_from_lossless_source(const LosslessSemanticSource& source) {
  // 只接受本工具明确支持的 S-expression 源格式。DISA JSON/XML 原文不能直接恢复为 SymbolLibraryIR，
  // 必须先由对应 DISA 解析器转回受校验的 lossless 扩展。
  if (source.schema_version != "1.0" || !is_supported_lossless_format(source.format_id) || source.content.empty()) {
    return std::nullopt;
  }

  try {
    const auto document = parse_s_expr_document(source.content);
    const auto root = detect_document_root(document);
    if (!root || root->format_id != source.format_id || root->kind != "symbol-library") {
      return std::nullopt;
    }
    return to_symbol_library_ir(parse_symbol_library(document));
  } catch (const SExprParseError&) {
    return std::nullopt;
  }
}

std::vector<SymbolSemanticChange> validate_lossless_summary(const SymbolLibraryIR& summary,
                                                            const SymbolLibraryIR& restored) {
  // 公开 canonical KiCad/GSch 输出会省略 property hide 标记；lossless 扩展仍可恢复原始隐藏语义。
  // 因此摘要校验忽略 property 的展示隐藏差异，但继续覆盖值、几何、pin 和其他当前 IR 语义。
  auto comparable_summary = summary;
  auto comparable_restored = restored;
  clear_property_hide_markers(comparable_summary);
  clear_property_hide_markers(comparable_restored);
  return diff_symbol_library_semantics(comparable_summary, comparable_restored);
}

}  // namespace kicad_interop
