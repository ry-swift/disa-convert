#include "disa_converter/converter.hpp"

#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/formats.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_semantics.hpp"

#include <algorithm>
#include <iterator>
#include <cctype>
#include <unordered_set>
#include <new>

namespace disa_converter {
namespace {

template <typename D>
Diagnostic diagnostic_from(const D& diagnostic) {
  std::string message = diagnostic.message;
  if (!diagnostic.path.empty()) message += " (" + diagnostic.path + ")";
  return {diagnostic.severity, diagnostic.code, std::move(message), "compatibility"};
}

std::string source_name(std::string_view path) {
  return std::string(path.substr(path.find_last_of("/\\") == path.npos ? 0 : path.find_last_of("/\\") + 1));
}

void unavailable(CliResult& result, std::string_view reason) {
  result.diagnostics.push_back({"warning", "DISA_NATIVE_VIEW_UNAVAILABLE",
      "完整语义已保留；兼容视图不可用，需要扩展读取器: " + std::string(reason), "compatibility"});
}

template <typename D>
bool compatibility_view(const std::vector<D>& diagnostics, CliResult& result) {
  // 输入合法性已由独立入口校验；旧 parser 的阻断只表示不能生成整份兼容视图。
  const auto blocked = std::find_if(diagnostics.begin(), diagnostics.end(), [](const auto& d) { return d.severity == "blocking"; });
  if (blocked != diagnostics.end()) {
    unavailable(result, blocked->code + " " + blocked->message);
    return false;
  }
  for (const auto& d : diagnostics) result.diagnostics.push_back(diagnostic_from(d));
  return true;
}

bool has_blocking(const std::vector<Diagnostic>& diagnostics);

bool valid_document(const detail::SemanticDocument& doc, CliResult& result, std::string_view name) {
  for (auto d : doc.diagnostics) {
    if (!name.empty()) d.message = std::string(name) + ": " + d.message;
    result.diagnostics.push_back(std::move(d));
  }
  return !has_blocking(doc.diagnostics);
}

bool has_blocking(const std::vector<Diagnostic>& diagnostics) {
  return std::any_of(diagnostics.begin(), diagnostics.end(), [](const Diagnostic& diagnostic) {
    return diagnostic.severity == "blocking";
  });
}

void fill_footprint_metrics(ConversionMetrics& metrics, const FootprintPackageIR& package) {
  metrics.footprint_count += package.footprints.size();
  for (const auto& footprint : package.footprints) {
    metrics.pad_count += footprint.pads.size();
    metrics.graphic_count += footprint.lines.size() + footprint.attributes.size();
  }
}

CliResult convert_symbol(const ConversionRequest& request, std::string_view source, std::string_view input_format,
                         std::string_view output_format) {
  CliResult result;
  result.format_id = std::string(input_format);
  result.kind = "symbol-library";
  result.metrics.source_bytes = request.source_bytes == 0U ? source.size() : request.source_bytes;

  SymbolLibraryIR library;
  std::vector<std::string> documents;
  auto parse_one = [&](std::string_view content, std::string_view file_name) {
    const auto full = detail::read_semantic_document(content, false);
    if (!valid_document(full, result, file_name)) return;
    bool view = false;
    try {
      const auto package = parse_disa_symbol_package_xml(content);
      if (compatibility_view(package.diagnostics, result)) {
        auto parsed = to_symbol_library_ir(package);
        library.symbols.insert(library.symbols.end(), std::make_move_iterator(parsed.symbols.begin()),
                               std::make_move_iterator(parsed.symbols.end()));
        view = true;
      }
    } catch (const std::bad_alloc&) { throw; }
      catch (const std::exception& error) { unavailable(result, error.what()); }
    result.metrics.symbol_count += full.roots.size();
    documents.push_back(detail::semantic_document_text(full, documents.size() + 1,
        source_name(file_name.empty() ? request.input_name : file_name), view ? "legacy" : "absent"));
  };

  if (request.batch_files.empty()) parse_one(source, {});
  else for (const auto& file : request.batch_files) parse_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics) || documents.empty()) {
    if (result.diagnostics.empty()) {
      result.diagnostics.push_back({"blocking", "EMPTY_SYMBOL_LIBRARY", "DISA input contains no symbols.", "parser"});
    }
    return result;
  }
  std::string content;
  try {
    std::string native;
    try { native = serialize_gsym(library); }
    catch (const std::bad_alloc&) { throw; }
    catch (const std::exception& error) {
      unavailable(result, error.what());
      native = serialize_gsym({});
      for (auto& document : documents) {
        const auto position = document.find("(native_view legacy)");
        if (position != document.npos) document.replace(position, 20, "(native_view absent)");
      }
    }
    content = detail::attach_semantics(std::move(native), documents);
  } catch (const std::exception& error) {
    result.diagnostics.push_back({"blocking", "GENERATED_GSYM_INVALID", error.what(), "export"});
    return result;
  }
  const std::string base = request.batch_files.empty()
                               ? default_artifact_base(request.input_name, input_format)
                               : request.input_directory_name.value_or("symbols");
  result.artifacts.push_back({base + ".gsym", std::string(output_format), "symbol-library", content});
  result.ok = true;
  result.exit_code = 0;
  return result;
}

CliResult convert_footprint(const ConversionRequest& request, std::string_view source, std::string_view input_format,
                            std::string_view output_format) {
  CliResult result;
  result.format_id = std::string(input_format);
  result.kind = "footprint";
  result.metrics.source_bytes = request.source_bytes == 0U ? source.size() : request.source_bytes;
  std::vector<Artifact> artifacts;
  std::size_t output_bytes = 0;

  auto convert_one = [&](std::string_view content, std::string_view file_name) {
    const auto full = detail::read_semantic_document(content, true);
    if (!valid_document(full, result, file_name)) return;
    DisaFootprintPackage package;
    bool projected = false;
    try {
      package = parse_disa_footprint_package_xml(content);
      projected = compatibility_view(package.diagnostics, result);
    } catch (const std::bad_alloc&) { throw; }
      catch (const std::exception& error) { unavailable(result, error.what()); }
    const std::string base = default_artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    for (std::size_t index = 0; index < full.roots.size(); ++index) {
      const auto& root = full.roots[index];
      bool view = false;
      std::string native = "(footprint " + detail::semantic_quote(root.name) + " (version 20260410) (generator gpcbeditor))";
      if (projected) {
        const auto found = std::find_if(package.ir.footprints.begin(), package.ir.footprints.end(),
                                       [&](const auto& f) { return f.id == root.id; });
        if (found != package.ir.footprints.end()) {
          FootprintPackageIR one{{*found}};
          try {
            const auto exported = export_gftp(one);
            view = exported.ok;
            if (view) { native = exported.content; fill_footprint_metrics(result.metrics, one); }
            else if (compatibility_view(exported.diagnostics, result)) unavailable(result, "兼容封装导出失败");
          } catch (const std::bad_alloc&) { throw; }
            catch (const std::exception& error) { unavailable(result, error.what()); }
        } else {
          unavailable(result, "兼容模型缺少当前封装");
        }
      }
      if (!view) ++result.metrics.footprint_count;
      const auto document = detail::semantic_document_text(full, 1,
          source_name(file_name.empty() ? request.input_name : file_name), view ? "legacy" : "absent", root.id);
      auto output = detail::attach_semantics(std::move(native), {document});
      if (output.size() > detail::kSemanticOutputLimit - output_bytes)
        throw std::length_error("单次转换输出总量超过 256 MiB 上限");
      output_bytes += output.size();
      const auto suffix = full.roots.size() > 1 ? "__fp_" + std::to_string(index + 1) : "";
      artifacts.push_back({base + suffix + ".gftp", std::string(output_format), "footprint", std::move(output)});
    }
  };

  if (request.batch_files.empty()) convert_one(source, {});
  else for (const auto& file : request.batch_files) convert_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics)) {
    return result;
  }
  if (artifacts.empty()) {
    result.diagnostics.push_back({"blocking", "EMPTY_FOOTPRINT_PACKAGE", "DISA input contains no footprints.", "parser"});
    return result;
  }
  std::unordered_set<std::string> names;
  for (const auto& artifact : artifacts) {
    auto name = artifact.filename;
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!names.insert(name).second) {
      result.diagnostics.push_back({"blocking", "OUTPUT_FILENAME_COLLISION", "目标文件名冲突: " + artifact.filename, "export"});
      return result;
    }
  }
  result.artifacts = std::move(artifacts);
  result.ok = true;
  result.exit_code = 0;
  return result;
}

}  // namespace

CliResult run_conversion(const ConversionRequest& request, std::string_view source) {
  constexpr std::size_t max_bytes = 5U * 1024U * 1024U;
  if (request.batch_files.empty() && source.size() > max_bytes) {
    auto result = argument_error_result("DISA input exceeds the 5 MiB parser limit.");
    result.exit_code = 1;
    result.metrics.source_bytes = source.size();
    result.diagnostics.front().code = "DISA_INPUT_TOO_LARGE";
    result.diagnostics.front().category = "parser";
    return result;
  }
  if (is_retired_json_input_format(request.input_format)) {
    return argument_error_result(std::string(kJsonDisaRetiredMessage));
  }
  if (!is_supported_input_format(request.input_format)) {
    return argument_error_result("Unsupported --input-format value: " + request.input_format);
  }
  if (!is_supported_output_format(request.output_format)) {
    return argument_error_result("Unsupported --format value: " + request.output_format);
  }

  std::string input_format = request.input_format;
  if (input_format == "auto") {
    if (!request.batch_files.empty()) return argument_error_result("Batch input requires a resolved input format.");
    std::string error;
    const auto detected = detect_input_format(source, request.input_name, error);
    if (!detected) {
      auto result = argument_error_result(error);
      result.exit_code = 1;
      result.diagnostics.front().code = "DISA_FORMAT_DETECTION_FAILED";
      result.diagnostics.front().category = "parser";
      return result;
    }
    input_format = *detected;
  }

  std::string output_format = request.output_format;
  if (output_format == "auto") {
    const auto resolved = auto_output_format_for_input(input_format);
    if (!resolved) return argument_error_result("Cannot resolve output format for " + input_format);
    output_format = std::string(*resolved);
  }
  if (!is_allowed_conversion_route(input_format, output_format)) {
    return argument_error_result("Input format " + input_format + " cannot produce " + output_format + '.');
  }
  try {
    return input_format == "disa-xml-dsym" ? convert_symbol(request, source, input_format, output_format)
                                          : convert_footprint(request, source, input_format, output_format);
  } catch (const std::exception& error) {
    CliResult result;
    result.diagnostics.push_back({"blocking", "SEMANTIC_OUTPUT_FAILED", error.what(), "export"});
    return result;
  }
}

}  // namespace disa_converter
