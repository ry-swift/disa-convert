#include "kicad_interop/symbol.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace kicad_interop {
namespace {

// lossless summary 只校验能证明“没有换错原文”的最低语义：符号数量、符号名和 pin 名/号。完整几何
// diff 仍交给常规 semantic diff，避免 extension 自身膨胀成第二套大型 IR。
struct PinSummary {
  std::string name;
  std::string number;
};

bool is_supported_lossless_format(std::string_view format_id) {
  return format_id == "kicad-symbol-lib" || format_id == "gsch-symbol-lib";
}

std::vector<PinSummary> flatten_pin_summary(const SymbolIR& symbol) {
  std::vector<PinSummary> pins;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) {
      pins.push_back({pin.name.value_or(""), pin.number.value_or("")});
    }
  }
  return pins;
}

void add_change(std::vector<SymbolSemanticChange>& changes, std::string path, std::string before,
                std::string after) {
  if (before != after) {
    changes.push_back({std::move(path), std::move(before), std::move(after)});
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
  std::vector<SymbolSemanticChange> changes;
  add_change(changes, "$.symbols.length", std::to_string(summary.symbols.size()),
             std::to_string(restored.symbols.size()));

  const std::size_t symbol_count = std::min(summary.symbols.size(), restored.symbols.size());
  for (std::size_t symbol_index = 0; symbol_index < symbol_count; ++symbol_index) {
    const auto& before_symbol = summary.symbols[symbol_index];
    const auto& after_symbol = restored.symbols[symbol_index];
    const std::string symbol_path = "$.symbols[" + std::to_string(symbol_index) + "]";
    add_change(changes, symbol_path + ".name", before_symbol.name, after_symbol.name);

    const auto before_pins = flatten_pin_summary(before_symbol);
    const auto after_pins = flatten_pin_summary(after_symbol);
    add_change(changes, symbol_path + ".pins.length", std::to_string(before_pins.size()),
               std::to_string(after_pins.size()));

    const std::size_t pin_count = std::min(before_pins.size(), after_pins.size());
    for (std::size_t pin_index = 0; pin_index < pin_count; ++pin_index) {
      const std::string pin_path = symbol_path + ".pins[" + std::to_string(pin_index) + "]";
      add_change(changes, pin_path + ".name", before_pins[pin_index].name, after_pins[pin_index].name);
      add_change(changes, pin_path + ".number", before_pins[pin_index].number, after_pins[pin_index].number);
    }
  }
  return changes;
}

}  // namespace kicad_interop
