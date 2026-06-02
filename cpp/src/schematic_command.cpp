#include "kicad_interop/core_contract.hpp"
#include "kicad_interop/schematic.hpp"
#include "kicad_interop/sexpr.hpp"

#include <algorithm>

namespace kicad_interop {
namespace {
// schematic 命令路线目前支持 KiCad 原理图 inspect/import/export/convert 的原文回写和 IR JSON。
// 与 symbol 不同，原理图尚未实现完整 semantic diff，因此 compare-source 必须显式阻断而不是静默忽略。
Diagnostic to_diagnostic(const SchematicExportDiagnostic& diagnostic) {
  return {diagnostic.severity, diagnostic.code, diagnostic.message, diagnostic.category};
}
Artifact to_artifact(const SchematicExportArtifact& artifact) {
  return {artifact.filename, artifact.format_id, artifact.kind, artifact.content};
}
bool has_blocking_diagnostic(const std::vector<Diagnostic>& diagnostics) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}
Diagnostic compare_source_unsupported() {
  return {"blocking",
          "SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED",
          "Schematic --compare-source is not supported in Phase 29; run without --compare-source or wait for schematic semantic diff support.",
          "arguments"};
}
std::string schematic_document_json(const SchematicIR& ir, int space) {
  return "{\"kind\":\"schematic\",\"formatId\":\"kicad-schematic\",\"ir\":" +
         serialize_schematic_ir_json(ir, space, false) + "}";
}
void fill_schematic_metrics(CliResult& result, const SchematicIR& ir, std::size_t source_bytes) {
  result.metrics.kind = "schematic";
  result.metrics.source_bytes = source_bytes;
  result.metrics.schematic_symbol_instance_count = ir.symbols.size();
  result.metrics.connection_node_count = ir.wires.size() + ir.buses.size() + ir.bus_entries.size() +
                                         ir.junctions.size() + ir.no_connects.size() + ir.labels.size() +
                                         ir.global_labels.size() + ir.hierarchical_labels.size() + ir.sheets.size();
}
}  // namespace

CliResult run_schematic_command(const SchematicCommandRequest& request, std::string_view source) {
  CliResult result = inspect_source(source, request.input);
  result.command = request.command;
  if (!result.ok || result.kind != "schematic") {
    return result.ok ? unavailable_command_result(request.command) : result;
  }

  const auto ast = parse_kicad_schematic(parse_s_expr_document(source));
  const auto ir = to_schematic_ir(ast);
  result.format_id = ast.format_id;
  result.kind = "schematic";
  fill_schematic_metrics(result, ir, source.size());
  result.diagnostics.clear();

  if (request.command == "import") {
    result.document_json = schematic_document_json(ir, request.space);
    return result;
  }

  if (request.compare_source_requested) {
    result.ok = false;
    result.exit_code = 2;
    result.artifacts.clear();
    result.diagnostics.push_back(compare_source_unsupported());
    return result;
  }

  if (request.formats.empty()) {
    return argument_error_result(request.command, "--format is required for export and convert");
  }

  const auto exported = export_schematic_artifacts(ast, ir, {
      .formats = request.formats, .filename = request.filename, .space = request.space, .trailing_newline = true});
  for (const auto& diagnostic : exported.diagnostics) result.diagnostics.push_back(to_diagnostic(diagnostic));
  for (const auto& artifact : exported.artifacts) result.artifacts.push_back(to_artifact(artifact));
  result.ok = exported.ok && !has_blocking_diagnostic(result.diagnostics);
  result.exit_code = result.ok ? 0 : 1;
  return result;
}

}  // namespace kicad_interop
