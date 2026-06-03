#include "kicad_interop/disa.hpp"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string_view>
#include <utility>

namespace kicad_interop {
namespace {

// DISA -> KiCad 电气类型映射采用保守默认：未知类型落到 unspecified。这样不会把外部未识别类型
// 错误提升为 power/input 等更强语义。
std::string encode_id_component(std::string value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '/') out += "%2F";
    else out.push_back(ch);
  }
  return out;
}

std::string kicad_electrical_type(std::string_view disa) {
  if (disa == "Input") return "input";
  if (disa == "Output") return "output";
  if (disa == "Bidirectional") return "bidirectional";
  if (disa == "ThreeState") return "tri_state";
  if (disa == "Passive") return "passive";
  if (disa == "OpenCollector") return "open_collector";
  if (disa == "Power") return "power_in";
  return "unspecified";
}

std::string sanitize_base_name(std::string name) {
  if (name.empty()) name = "symbol";
  for (char& ch : name) {
    const auto byte = static_cast<unsigned char>(ch);
    if (!std::isalnum(byte) && ch != '-' && ch != '_' && ch != '.') ch = '_';
  }
  name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
  return name.empty() ? "symbol" : name;
}

SymbolExportDiagnostic blocking(std::string code, std::string message) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .category = "export"};
}

bool has_blocking_export_diagnostic(const SymbolExportResult& result) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

std::optional<LosslessSemanticSource> symbol_lossless_source(const SymbolIR& symbol,
                                                             const SymbolExportOptions& options,
                                                             bool single_symbol) {
  // 单符号导出可以继续携带原始整文件 source；多符号库拆成多个 DSYM 时，每个 DSYM 的显式摘要只包含
  // 一个 symbol，因此 lossless source 也必须收敛到同一个 symbol。否则生成后自校验会拿 1 个 symbol
  // 的 DISA 摘要去比对整库 source，目录回转也会因为重复恢复整库而放大输入体积和符号数量。
  if (!options.lossless_source || single_symbol) return options.lossless_source;

  SymbolLibraryIR library;
  library.symbols.push_back(symbol);
  if (options.lossless_source->format_id == "kicad-symbol-lib") {
    return make_lossless_source("kicad-symbol-lib",
                                serialize_kicad_symbol_library_from_ir(library, options.trailing_newline));
  }
  if (options.lossless_source->format_id == "gsch-symbol-lib") {
    return make_lossless_source("gsch-symbol-lib",
                                serialize_gsch_symbol_library_from_ir(library, options.trailing_newline));
  }
  // 只有 KiCad/GSch 原文能恢复为 SymbolLibraryIR。其他 lossless 来源保留原样写入，交给对应解析器
  // 按格式合同处理，避免在这里把 DISA 自身的跨格式信息误改成 S-expression。
  return options.lossless_source;
}

std::string artifact_filename(const SymbolIR& symbol, const SymbolExportOptions& options, std::string_view suffix,
                              bool single_symbol, std::size_t symbol_index) {
  if (single_symbol && options.filename) return sanitize_base_name(*options.filename) + std::string(suffix);
  if (!single_symbol) {
    // 目录输入层会按文件名做稳定排序；多符号库拆成多个 DSYM 时显式写入序号，才能在跨文件系统、
    // 压缩包或 PC 临时目录中恢复原始符号顺序，而不是退化成字母序。
    std::ostringstream prefix;
    prefix << std::setw(4) << std::setfill('0') << (symbol_index + 1U) << "-";
    return prefix.str() + sanitize_base_name(symbol.name) + std::string(suffix);
  }
  return sanitize_base_name(symbol.name) + std::string(suffix);
}

}  // namespace

bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package) {
  // 如果 DSYM 携带且通过校验的 KiCad/GSch lossless 源，优先恢复完整 IR；否则只能使用 DISA 原生
  // 子集，避免把缺失的 KiCad 几何或高级属性凭空补出来。
  if (package.lossless_source && !has_blocking_disa_diagnostic(package)) {
    if (const auto restored = ir_from_lossless_source(*package.lossless_source)) {
      return *restored;
    }
  }

  SymbolLibraryIR library;
  library.generator = "disa-symbol-package";
  for (const auto& source_symbol : package.symbols) {
    SymbolIR symbol;
    symbol.id = "disa:symbol:" + encode_id_component(source_symbol.id);
    symbol.name = source_symbol.name.empty() ? source_symbol.id : source_symbol.name;
    symbol.pin_names = PinDisplayOptions{.offset = 0.508};

    SymbolUnitIR unit;
    unit.id = symbol.id + "/unit:1";
    unit.name = "1";
    for (const auto& source_pin : source_symbol.pins) {
      PinIR pin;
      pin.id = unit.id + "/pin:" + encode_id_component(source_pin.id);
      pin.electrical_type = kicad_electrical_type(source_pin.electrical_type);
      pin.graphic_style = "line";
      pin.at = source_pin.at;
      pin.length = source_pin.length;
      pin.hidden = !source_pin.visible;
      pin.name = source_pin.name;
      pin.number = source_pin.number;
      unit.pins.push_back(std::move(pin));
    }
    symbol.units.push_back(std::move(unit));
    library.symbols.push_back(std::move(symbol));
  }
  return library;
}

SymbolExportResult export_disa_symbol_artifacts(const SymbolLibraryIR& ir, const SymbolExportOptions& options,
                                                std::string_view format_id) {
  SymbolExportResult result;
  if (ir.symbols.empty()) {
    result.diagnostics.push_back(blocking("EMPTY_SYMBOL_LIBRARY", "Cannot export DISA DSYM from an empty symbol library."));
    result.ok = false;
    return result;
  }

  const bool single_symbol = ir.symbols.size() == 1U;
  for (std::size_t symbol_index = 0; symbol_index < ir.symbols.size(); ++symbol_index) {
    const auto& symbol = ir.symbols[symbol_index];
    // 多符号库导出为多个 DSYM artifact；强行把多个 KiCad symbol 塞进单个外部符号对象会让对象身份、
    // 文件名和回转语义都变得含糊。
    const auto artifact_lossless_source = symbol_lossless_source(symbol, options, single_symbol);
    std::string content;
    std::string filename;
    if (format_id == "disa-json-dsym") {
      filename = artifact_filename(symbol, options, ".json.dsym", single_symbol, symbol_index);
      content = serialize_disa_symbol_package_json(symbol, options.space, options.trailing_newline,
                                                   artifact_lossless_source);
      if (has_blocking_disa_diagnostic(parse_disa_symbol_package_json(content))) {
        result.diagnostics.push_back(blocking("GENERATED_DISA_INVALID", "Generated DISA JSON DSYM did not reparse."));
        continue;
      }
    } else if (format_id == "disa-xml-dsym") {
      filename = artifact_filename(symbol, options, ".xml.dsym", single_symbol, symbol_index);
      content = serialize_disa_symbol_package_xml(symbol, options.trailing_newline, artifact_lossless_source);
      if (has_blocking_disa_diagnostic(parse_disa_symbol_package_xml(content))) {
        result.diagnostics.push_back(blocking("GENERATED_DISA_INVALID", "Generated DISA XML DSYM did not reparse."));
        continue;
      }
    } else {
      result.diagnostics.push_back(blocking("UNSUPPORTED_EXPORT", "Unsupported DISA export format: " + std::string(format_id)));
      continue;
    }
    result.artifacts.push_back({std::move(filename), std::string(format_id), "symbol-library", std::move(content)});
  }

  result.ok = !has_blocking_export_diagnostic(result);
  return result;
}

}  // namespace kicad_interop
