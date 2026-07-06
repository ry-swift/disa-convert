#include "kicad_interop/command_pipeline.hpp"
#include "kicad_interop/formats.hpp"

#include <optional>
#include <sstream>

namespace kicad_interop {
namespace {

using AdapterRunner = CliResult (*)(const CommandPipelineRequest&, std::string_view);

struct DomainAdapter {
  DocumentKind kind;
  AdapterRunner run;
};

std::string metadata_document_json(const CommandPipelineRequest& request, const CliResult& inspected) {
  std::ostringstream out;
  out << "{\"phase\":\"26\",\"command\":\"" << request.command << "\",\"inputFormat\":\""
      << request.input_format << "\",\"sourceBytes\":" << inspected.metrics.source_bytes << "}";
  return out.str();
}

Artifact metadata_artifact(const CommandPipelineRequest& request, const CliResult& inspected,
                           std::string_view format_id) {
  Artifact artifact;
  artifact.format_id = std::string(format_id);
  artifact.kind = inspected.kind;
  artifact.filename = request.filename.value_or("artifact") + std::string(default_extension_for_format(format_id));
  artifact.content = "{\"schemaVersion\":\"1.0\",\"phase\":\"26\",\"semanticStatus\":\"scaffold-only\","
                     "\"formatId\":\"" + artifact.format_id + "\",\"kind\":\"" + artifact.kind +
                     "\",\"sourceBytes\":" + std::to_string(inspected.metrics.source_bytes) + "}";
  return artifact;
}

CliResult run_symbol_adapter(const CommandPipelineRequest& request, std::string_view source) {
  auto compare_source = request.compare_source;
  if (!compare_source && !request.compare_source_name.empty() && request.compare_source_loader) {
    // compare-source 的文件 IO 是 CLI port，只有支持 semantic diff 的 symbol adapter 才会触发；
    // schematic/footprint unsupported 路线不应因为一个不存在的 compare 文件提前变成 IO 错误。
    compare_source = request.compare_source_loader();
  }
  return run_symbol_command({
      .command = request.command,
      .input = request.input,
      .input_format = request.input_format,
      .formats = request.formats,
      .filename = request.filename,
      .compare_source = compare_source,
      .compare_source_name = request.compare_source_name,
      .batch_files = request.batch_files,
      .input_directory_name = request.input_directory_name,
      .source_bytes = request.source_bytes,
      .space = request.space,
  }, source);
}

CliResult run_schematic_adapter(const CommandPipelineRequest& request, std::string_view source) {
  return run_schematic_command({
      .command = request.command,
      .input = request.input,
      .input_format = request.input_format,
      .formats = request.formats,
      .filename = request.filename,
      .compare_source_requested = !request.compare_source_name.empty(),
      .compare_source_name = request.compare_source_name,
      .source_bytes = request.source_bytes,
      .space = request.space,
  }, source);
}

CliResult run_footprint_adapter(const CommandPipelineRequest& request, std::string_view source) {
  return run_footprint_command({
      .command = request.command,
      .input = request.input,
      .input_format = request.input_format,
      .formats = request.formats,
      .filename = request.filename,
      .batch_files = request.batch_files,
      .input_directory_name = request.input_directory_name,
      .source_bytes = request.source_bytes,
      .space = request.space,
  }, source);
}

std::optional<DomainAdapter> adapter_for_kind(DocumentKind kind) {
  constexpr DomainAdapter kAdapters[] = {
      {DocumentKind::SymbolLibrary, run_symbol_adapter},
      {DocumentKind::Schematic, run_schematic_adapter},
      {DocumentKind::Footprint, run_footprint_adapter},
  };
  for (const auto& adapter : kAdapters) {
    if (adapter.kind == kind) return adapter;
  }
  return std::nullopt;
}

std::optional<std::string> resolve_auto_output_formats(CommandPipelineRequest& request,
                                                       std::string_view input_format) {
  for (auto& format : request.formats) {
    if (format != "auto") continue;
    const auto resolved = auto_output_format_for_input(input_format);
    if (!resolved) {
      return "Cannot resolve --format auto for input format " + std::string(input_format);
    }
    format = std::string(*resolved);
  }
  return std::nullopt;
}

CliResult run_scaffold_route(const CommandPipelineRequest& request, CliResult inspected) {
  if (request.command == "import") {
    inspected.document_json = metadata_document_json(request, inspected);
    return inspected;
  }
  if (request.formats.empty()) return argument_error_result(request.command, "--format is required for export and convert");

  const auto kind = document_kind_from_string(inspected.kind);
  if (!kind) return unavailable_command_result(request.command);

  inspected.format_id = request.formats.front();
  inspected.document_json = metadata_document_json(request, inspected);
  for (const auto& format_id : request.formats) {
    if (!supports_scaffold_artifact(*kind, format_id)) return unavailable_command_result(request.command);
    inspected.artifacts.push_back(metadata_artifact(request, inspected, format_id));
  }
  return inspected;
}

CliResult run_batch_route(const CommandPipelineRequest& request) {
  auto resolved_request = request;
  if (const auto error = resolve_auto_output_formats(resolved_request, resolved_request.input_format)) {
    return argument_error_result(request.command, *error);
  }
  const auto* format = find_format(resolved_request.input_format);
  if (format == nullptr || !format->supports_directory_input) {
    return argument_error_result(request.command, "Directory input only supports registered directory-capable formats.");
  }
  const auto adapter = adapter_for_kind(format->kind);
  if (!adapter) return unavailable_command_result(request.command);
  return adapter->run(resolved_request, {});
}

}  // namespace

CliResult run_command_pipeline(const CommandPipelineRequest& request, std::string_view source) {
  if (!is_supported_input_format(request.input_format)) {
    return argument_error_result(request.command, "Unsupported --input-format value: " + request.input_format);
  }
  if (!request.batch_files.empty()) return run_batch_route(request);

  auto inspected = inspect_source(source, request.input);
  inspected.command = request.command;
  if (!inspected.ok) return inspected;

  if (request.input_format != "auto" && inspected.format_id != request.input_format) {
    return argument_error_result(request.command, "--input-format " + request.input_format +
                                                  " does not match detected format " + inspected.format_id);
  }
  if (request.command == "inspect" || request.command == "validate") return inspected;

  auto resolved_request = request;
  if (const auto error = resolve_auto_output_formats(resolved_request, inspected.format_id)) {
    return argument_error_result(request.command, *error);
  }

  const auto kind = document_kind_from_string(inspected.kind);
  if (kind) {
    if (const auto adapter = adapter_for_kind(*kind)) return adapter->run(resolved_request, source);
  }
  return run_scaffold_route(resolved_request, std::move(inspected));
}

}  // namespace kicad_interop
