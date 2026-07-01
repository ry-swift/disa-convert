#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/disa.hpp"
#include "kicad_interop/sexpr.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>

namespace kicad_interop {
namespace {

// command 层把 CLI 请求串起 parser -> IR -> exporter，并统一诊断语义。解析器和导出器保持各自格式
// 内聚；跨格式 lossless 回补、批处理合并和 compare-source guard 都在这里协调。
struct ParsedSymbolInput {
  SymbolLibraryAst ast;
  SymbolLibraryIR ir;
  std::string format_id;
  std::vector<Diagnostic> diagnostics;
  std::size_t source_bytes = 0;
};

Diagnostic to_diagnostic(const SymbolExportDiagnostic& diagnostic) {
  return {
      diagnostic.severity,
      diagnostic.code,
      diagnostic.message,
      diagnostic.category,
  };
}

Diagnostic to_diagnostic(const DisaDiagnostic& diagnostic) {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) {
    message += " (" + diagnostic.path + ")";
  }
  return {diagnostic.severity, diagnostic.code, std::move(message), "parser"};
}

Artifact to_artifact(const SymbolExportArtifact& artifact) {
  return {
      artifact.filename,
      artifact.format_id,
      artifact.kind,
      artifact.content,
  };
}

bool has_blocking_diagnostic(const std::vector<Diagnostic>& diagnostics) {
  for (const auto& diagnostic : diagnostics) {
    if (diagnostic.severity == "blocking") {
      return true;
    }
  }
  return false;
}

bool is_disa_format(std::string_view format_id) {
  return format_id == "disa-json-dsym" || format_id == "disa-xml-dsym";
}

bool is_disa_batch_output_format(std::string_view format_id) {
  return format_id == "kicad-symbol-lib" || format_id == "gsch-symbol-lib";
}

bool is_supported_lossless_format(std::string_view format_id) {
  return format_id == "kicad-symbol-lib" || format_id == "gsch-symbol-lib";
}

Diagnostic blocking_diagnostic(std::string code, std::string message, std::string category) {
  return {"blocking", std::move(code), std::move(message), std::move(category)};
}

void clear_property_hide_markers(SymbolLibraryIR& library) {
  for (auto& symbol : library.symbols) {
    for (auto& property : symbol.properties) {
      property.hidden.reset();
      if (property.effects) property.effects->hidden.reset();
    }
  }
}

void apply_lossless_extension(ParsedSymbolInput& parsed, const SymbolLibraryIR& summary_ir) {
  // lossless 扩展只有在摘要能匹配当前文件显式内容时才恢复；否则宁可阻断，也不能用旧扩展覆盖已经
  // 被修改过的新文件语义。
  if (!parsed.ast.lossless_source) return;
  const auto restored = ir_from_lossless_source(*parsed.ast.lossless_source);
  if (!restored) {
    if (is_supported_lossless_format(parsed.ast.lossless_source->format_id)) {
      parsed.diagnostics.push_back(blocking_diagnostic("LOSSLESS_EXTENSION_INVALID",
                                                       "Lossless extension content could not be parsed.",
                                                       "parser"));
    }
    return;
  }

  const auto changes = validate_lossless_summary(summary_ir, *restored);
  if (!changes.empty()) {
    const auto& first = changes.front();
    parsed.diagnostics.push_back(blocking_diagnostic(
        "LOSSLESS_EXTENSION_MISMATCH",
        "Lossless extension summary mismatch: changeCount=" + std::to_string(changes.size()) +
            " firstDifferencePath=" + first.path + " before=" + first.before + " after=" + first.after,
        "parser"));
    return;
  }
  parsed.ir = *restored;
}

ParsedSymbolInput parse_symbol_input(std::string_view source, std::string_view format_id) {
  ParsedSymbolInput parsed;
  parsed.format_id = std::string(format_id);
  parsed.source_bytes = source.size();
  if (format_id == "disa-json-dsym") {
    const auto package = parse_disa_symbol_package_json(source);
    parsed.format_id = package.format_id;
    parsed.ir = to_symbol_library_ir(package);
    parsed.ast.format_id = package.format_id;
    parsed.ast.root_token = package.format_id;
    parsed.ast.lossless_source = package.lossless_source;
    for (const auto& diagnostic : package.diagnostics) parsed.diagnostics.push_back(to_diagnostic(diagnostic));
    return parsed;
  }
  if (format_id == "disa-xml-dsym") {
    const auto package = parse_disa_symbol_package_xml(source);
    parsed.format_id = package.format_id;
    parsed.ir = to_symbol_library_ir(package);
    parsed.ast.format_id = package.format_id;
    parsed.ast.root_token = package.format_id;
    parsed.ast.lossless_source = package.lossless_source;
    for (const auto& diagnostic : package.diagnostics) parsed.diagnostics.push_back(to_diagnostic(diagnostic));
    return parsed;
  }

  const auto document = parse_s_expr_document(source);
  parsed.ast = parse_symbol_library(document);
  const auto summary_ir = to_symbol_library_ir(parsed.ast);
  parsed.ir = summary_ir;
  parsed.format_id = parsed.ast.format_id;
  apply_lossless_extension(parsed, summary_ir);
  if (!parsed.ast.lossless_source) {
    parsed.ast.lossless_source = make_lossless_source(parsed.format_id, source);
  }
  return parsed;
}

ParsedSymbolInput parse_disa_batch_input(const SymbolCommandRequest& request) {
  ParsedSymbolInput parsed;
  parsed.format_id = request.input_format;
  parsed.source_bytes = request.source_bytes;
  parsed.ast.format_id = request.input_format;
  parsed.ast.root_token = request.input_format;
  parsed.ir.generator = "disa-symbol-package";

  std::vector<std::string> restored_sources;
  for (const auto& file : request.batch_files) {
    // DISA 目录可能来自同一个 KiCad 源拆出的多个 DSYM。相同 lossless 源只记录一次，避免回写时
    // 重复恢复同一份原文并造成符号重复。
    const auto package = request.input_format == "disa-xml-dsym"
                           ? parse_disa_symbol_package_xml(file.source)
                           : parse_disa_symbol_package_json(file.source);
    for (const auto& diagnostic : package.diagnostics) parsed.diagnostics.push_back(to_diagnostic(diagnostic));
    if (package.lossless_source && ir_from_lossless_source(*package.lossless_source)) {
      const auto source_key = package.lossless_source->format_id + "\n" + package.lossless_source->content;
      if (std::find(restored_sources.begin(), restored_sources.end(), source_key) != restored_sources.end()) {
        continue;
      }
      restored_sources.push_back(source_key);
      if (!parsed.ast.lossless_source) parsed.ast.lossless_source = package.lossless_source;
    }
    const auto file_ir = to_symbol_library_ir(package);
    parsed.ir.symbols.insert(parsed.ir.symbols.end(), file_ir.symbols.begin(), file_ir.symbols.end());
  }
  // 多个 DSYM 文件各自携带单符号 lossless source 时，最终合并库不能继续挂第一份 source；否则后续
  // 再解析生成的 KiCad artifact 会拿“整批符号摘要”去校验“单符号原文”，形成新的 mismatch。
  if (parsed.ast.lossless_source) {
    if (const auto restored = ir_from_lossless_source(*parsed.ast.lossless_source)) {
      if (!validate_lossless_summary(parsed.ir, *restored).empty()) parsed.ast.lossless_source.reset();
    }
  }
  return parsed;
}

std::string symbol_document_json(std::string_view format_id, const SymbolLibraryIR& ir, int space) {
  const auto ir_json = serialize_symbol_library_json(ir, space, false);
  return "{\"kind\":\"symbol-library\",\"formatId\":\"" + std::string(format_id) + "\",\"ir\":" + ir_json + "}";
}

std::optional<Diagnostic> parse_kicad_symbol_ir(std::string_view source, SymbolLibraryIR& ir, std::string_view label) {
  try {
    const auto document = parse_s_expr_document(source);
    const auto root = detect_document_root(document);
    if (!root || root->format_id != "kicad-symbol-lib") {
      return blocking_diagnostic("UNSUPPORTED_FORMAT", std::string(label) + " must be a KiCad symbol library.",
                                 "parser");
    }
    ir = to_symbol_library_ir(parse_symbol_library(document));
    return std::nullopt;
  } catch (const SExprParseError& error) {
    return blocking_diagnostic("CPP_SEXPR_PARSE_ERROR", std::string(label) + " parse failed: " + error.message(),
                               "parser");
  }
}

std::optional<Diagnostic> compare_source_guard(const SymbolCommandRequest& request,
                                               const SymbolExportResult& exported) {
  if (!request.compare_source) return std::nullopt;
  const auto artifact = std::find_if(exported.artifacts.begin(), exported.artifacts.end(), [](const auto& item) {
    return item.format_id == "kicad-symbol-lib";
  });
  if (artifact == exported.artifacts.end()) return std::nullopt;

  SymbolLibraryIR before;
  if (auto diagnostic = parse_kicad_symbol_ir(*request.compare_source, before, "--compare-source")) return diagnostic;
  SymbolLibraryIR after;
  if (auto diagnostic = parse_kicad_symbol_ir(artifact->content, after, "Generated artifact")) return diagnostic;

  clear_property_hide_markers(before);
  clear_property_hide_markers(after);
  const auto changes = diff_symbol_library_semantics(before, after);
  if (changes.empty()) return std::nullopt;
  const auto& first = changes.front();
  return blocking_diagnostic("SEMANTIC_DIFF",
                             "Semantic diff failed: changeCount=" + std::to_string(changes.size()) +
                                 " firstDifferencePath=" + first.path + " before=" + first.before +
                                 " after=" + first.after,
                             "semantic-diff");
}

}  // namespace

CliResult run_symbol_command(const SymbolCommandRequest& request, std::string_view source) {
  const bool is_batch = !request.batch_files.empty();
  CliResult result;
  result.command = request.command;
  if (is_batch) {
    if (request.command != "convert") return argument_error_result(request.command, "Directory input is only supported for convert.");
    if (request.formats.size() != 1U || !is_disa_batch_output_format(request.formats.front())) {
      return argument_error_result(request.command,
                                   "DISA directory input only supports convert --format kicad-symbol-lib or gsch-symbol-lib.");
    }
    result.ok = true;
    result.exit_code = 0;
    result.format_id = request.input_format;
    result.kind = "symbol-library";
    result.metrics.source_bytes = request.source_bytes;
  } else {
    result = inspect_source(source, request.input);
    result.command = request.command;
    if (!result.ok || result.kind != "symbol-library") {
      return result.ok ? unavailable_command_result(request.command) : result;
    }
  }

  const std::string format_id = request.input_format != "auto" ? request.input_format : result.format_id;
  const auto parsed = is_batch ? parse_disa_batch_input(request) : parse_symbol_input(source, format_id);
  if (is_disa_format(format_id)) {
    // DISA 路线已经进入真实语义解析，不再适用 Phase 26 “只识别外壳”的 baseline warning。
    result.diagnostics.clear();
  }
  result.format_id = parsed.format_id;
  result.metrics.source_bytes = parsed.source_bytes;
  result.metrics.kind = "symbol-library";
  result.metrics.symbol_definition_count = parsed.ir.symbols.size();
  for (const auto& diagnostic : parsed.diagnostics) result.diagnostics.push_back(diagnostic);
  if (has_blocking_diagnostic(result.diagnostics)) {
    result.ok = false;
    result.exit_code = 1;
    return result;
  }

  if (request.command == "import") {
    result.document_json = symbol_document_json(parsed.format_id, parsed.ir, request.space);
    return result;
  }

  if (request.formats.empty()) {
    return argument_error_result(request.command, "--format is required for export and convert");
  }

  const auto default_filename = is_batch && !request.filename ? request.input_directory_name : request.filename;
  const auto exported = export_symbol_artifacts(parsed.ast, parsed.ir, {
      .formats = request.formats,
      .filename = default_filename,
      .space = request.space,
      .trailing_newline = true,
      .lossless_source = parsed.ast.lossless_source});
  for (const auto& diagnostic : exported.diagnostics) {
    result.diagnostics.push_back(to_diagnostic(diagnostic));
  }
  if (auto diagnostic = compare_source_guard(request, exported)) {
    result.diagnostics.push_back(*diagnostic);
    result.ok = false;
    result.exit_code = 1;
    return result;
  }
  for (const auto& artifact : exported.artifacts) {
    result.artifacts.push_back(to_artifact(artifact));
  }
  result.ok = exported.ok && !has_blocking_diagnostic(result.diagnostics);
  result.exit_code = result.ok ? 0 : 1;
  return result;
}

}  // namespace kicad_interop
