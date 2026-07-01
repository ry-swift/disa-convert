#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/footprint.hpp"
#include "kicad_interop/sexpr.hpp"

#include <algorithm>
#include <string_view>

namespace kicad_interop {
namespace {

struct ParsedFootprintInput {
  KicadFootprintAst ast;
  FootprintPackageIR ir;
  std::string format_id;
  std::vector<Diagnostic> diagnostics;
  std::size_t source_bytes = 0;
};

Diagnostic to_diagnostic(const FootprintDiagnostic& diagnostic, std::string category) {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) message += " (" + diagnostic.path + ")";
  return {diagnostic.severity, diagnostic.code, std::move(message), std::move(category)};
}

bool has_blocking(const std::vector<Diagnostic>& diagnostics) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

ParsedFootprintInput parse_footprint_input(std::string_view source, std::string_view format_id) {
  // CLI 已通过 inspect 判断 kind=footprint，但具体输入仍需要按用户指定/自动识别格式重新解析。
  // DFOO 输入把原文作为 lossless source 保存，KiCad 输入则保留 `.kicad_mod` 原文；后续导出可用同一
  // FootprintExportOptions 决定是生成规范化文件，还是保护未建模的原始语义。
  ParsedFootprintInput parsed;
  parsed.format_id = std::string(format_id);
  parsed.source_bytes = source.size();
  if (format_id == "disa-json-dfoo") {
    const auto package = parse_disa_footprint_package_json(source);
    parsed.format_id = package.format_id;
    parsed.ir = package.ir;
    parsed.ast.format_id = package.format_id;
    parsed.ast.root_token = package.format_id;
    parsed.ast.lossless_source = package.lossless_source.value_or(make_footprint_lossless_source(package.format_id, source));
    for (const auto& diagnostic : package.diagnostics) parsed.diagnostics.push_back(to_diagnostic(diagnostic, "parser"));
    return parsed;
  }
  if (format_id == "disa-xml-dfoo") {
    const auto package = parse_disa_footprint_package_xml(source);
    parsed.format_id = package.format_id;
    parsed.ir = package.ir;
    parsed.ast.format_id = package.format_id;
    parsed.ast.root_token = package.format_id;
    parsed.ast.lossless_source = package.lossless_source.value_or(make_footprint_lossless_source(package.format_id, source));
    for (const auto& diagnostic : package.diagnostics) parsed.diagnostics.push_back(to_diagnostic(diagnostic, "parser"));
    return parsed;
  }

  parsed.ast = parse_kicad_footprint(parse_s_expr_document(source));
  parsed.ir = parsed.ast.ir;
  parsed.format_id = parsed.ast.format_id;
  parsed.ast.lossless_source = make_footprint_lossless_source(parsed.format_id, source);
  return parsed;
}

std::string footprint_document_json(std::string_view format_id, const FootprintPackageIR& ir, int space) {
  return "{\"kind\":\"footprint\",\"formatId\":\"" + std::string(format_id) + "\",\"ir\":" +
         serialize_footprint_ir_json(ir, space, false) + "}";
}

void fill_metrics(CliResult& result, const FootprintPackageIR& ir, std::size_t source_bytes) {
  result.metrics.kind = "footprint";
  result.metrics.source_bytes = source_bytes;
  result.metrics.footprint_count = 0;
  result.metrics.footprint_pad_count = 0;
  result.metrics.footprint_graphic_count = 0;
  result.metrics.footprint_count = ir.footprints.size();
  for (const auto& footprint : ir.footprints) {
    result.metrics.footprint_pad_count += footprint.pads.size();
    result.metrics.footprint_graphic_count += footprint.lines.size() + footprint.attributes.size();
  }
}

Artifact to_artifact(const FootprintExportArtifact& artifact) {
  return {.filename = artifact.filename, .format_id = artifact.format_id, .kind = artifact.kind, .content = artifact.content};
}

std::string batch_base_name(std::string_view file_name) {
  std::string base(file_name);
  constexpr std::string_view kSuffixes[] = {".json.dfoo", ".xml.dfoo", ".kicad_mod"};
  for (const auto suffix : kSuffixes) {
    if (base.size() >= suffix.size() &&
        std::string_view(base).substr(base.size() - suffix.size()) == suffix) {
      base.resize(base.size() - suffix.size());
      break;
    }
  }
  return base.empty() ? "footprint" : base;
}

CliResult run_footprint_batch_command(const FootprintCommandRequest& request) {
  if (request.command != "convert") return argument_error_result(request.command, "Directory input is only supported for convert");
  if (request.formats.empty()) return argument_error_result(request.command, "--format is required for export and convert");

  CliResult result;
  result.command = request.command;
  result.ok = true;
  result.exit_code = 0;
  result.format_id = request.input_format;
  result.kind = "footprint";
  result.metrics.kind = "footprint";
  result.metrics.source_bytes = request.source_bytes;

  for (const auto& file : request.batch_files) {
    const auto parsed = parse_footprint_input(file.source, request.input_format);
    result.metrics.footprint_count += parsed.ir.footprints.size();
    for (const auto& footprint : parsed.ir.footprints) {
      result.metrics.footprint_pad_count += footprint.pads.size();
      result.metrics.footprint_graphic_count += footprint.lines.size() + footprint.attributes.size();
    }
    for (auto diagnostic : parsed.diagnostics) {
      diagnostic.message = file.file_name + ": " + diagnostic.message;
      result.diagnostics.push_back(std::move(diagnostic));
    }
    if (has_blocking(parsed.diagnostics)) continue;

    const auto exported = export_footprint_artifacts(parsed.ast, parsed.ir, {
        .formats = request.formats,
        .filename = batch_base_name(file.file_name),
        .space = request.space,
        .trailing_newline = true,
        .lossless_source = parsed.ast.lossless_source,
    });
    for (auto diagnostic : exported.diagnostics) {
      auto converted = to_diagnostic(diagnostic, "export");
      converted.message = file.file_name + ": " + converted.message;
      result.diagnostics.push_back(std::move(converted));
    }
    for (const auto& artifact : exported.artifacts) result.artifacts.push_back(to_artifact(artifact));
  }
  result.ok = !has_blocking(result.diagnostics);
  result.exit_code = result.ok ? 0 : 1;
  if (!result.ok) result.artifacts.clear();
  return result;
}

}  // namespace

CliResult run_footprint_command(const FootprintCommandRequest& request, std::string_view source) {
  // footprint 命令只处理已经识别为 footprint 的输入。symbol/schematic 到 footprint 的请求会停留在各自
  // command 路线并返回 unsupported export，防止缺少物理封装几何时生成误导性的空 footprint。
  if (!request.batch_files.empty()) return run_footprint_batch_command(request);

  CliResult result = inspect_source(source, request.input);
  result.command = request.command;
  if (!result.ok || result.kind != "footprint") return result.ok ? unavailable_command_result(request.command) : result;

  const std::string format_id = request.input_format != "auto" ? request.input_format : result.format_id;
  const auto parsed = parse_footprint_input(source, format_id);
  result.format_id = parsed.format_id;
  result.kind = "footprint";
  result.diagnostics.clear();
  fill_metrics(result, parsed.ir, parsed.source_bytes);
  for (const auto& diagnostic : parsed.diagnostics) result.diagnostics.push_back(diagnostic);
  if (has_blocking(result.diagnostics)) {
    result.ok = false;
    result.exit_code = 1;
    return result;
  }

  if (request.command == "import") {
    result.document_json = footprint_document_json(parsed.format_id, parsed.ir, request.space);
    return result;
  }
  if (request.formats.empty()) return argument_error_result(request.command, "--format is required for export and convert");

  const auto exported = export_footprint_artifacts(parsed.ast, parsed.ir, {
      .formats = request.formats,
      .filename = request.filename,
      .space = request.space,
      .trailing_newline = true,
      .lossless_source = parsed.ast.lossless_source,
  });
  for (const auto& diagnostic : exported.diagnostics) {
    result.diagnostics.push_back(to_diagnostic(diagnostic, "export"));
  }
  for (const auto& artifact : exported.artifacts) result.artifacts.push_back(to_artifact(artifact));
  result.ok = exported.ok && !has_blocking(result.diagnostics);
  result.exit_code = result.ok ? 0 : 1;
  return result;
}

}  // namespace kicad_interop
