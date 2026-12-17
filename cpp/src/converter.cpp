#include "disa_converter/converter.hpp"

#include "disa_converter/disa.hpp"
#include "disa_converter/footprint.hpp"
#include "disa_converter/formats.hpp"
#include "disa_converter/sexpr.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_semantics.hpp"
#include "disa_symbol_common.hpp"
#include "disa_parse_internal.hpp"
#include "disa_geometry.hpp"

#include <algorithm>
#include <iterator>
#include <cctype>
#include <map>
#include <unordered_map>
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

void unavailable(CliResult& result, std::string_view reason) {
  result.diagnostics.push_back({"blocking", "DISA_NATIVE_VIEW_UNAVAILABLE",
      "无法生成有效目标图形，转换未写盘: " + std::string(reason), "export"});
}

void resource_limit(CliResult& result, const std::exception& error) {
  result.diagnostics.push_back({"blocking", "RESOURCE_LIMIT_EXCEEDED", error.what(), "resource"});
}

template <typename D>
bool collect_diagnostics(const std::vector<D>& diagnostics, CliResult& result) {
  for (const auto& d : diagnostics) result.diagnostics.push_back(diagnostic_from(d));
  return std::none_of(diagnostics.begin(), diagnostics.end(), [](const auto& d) { return d.severity == "blocking"; });
}

bool has_blocking(const std::vector<Diagnostic>& diagnostics);

bool valid_document(const detail::SemanticDocument& doc, CliResult& result, std::string_view name,
                    std::size_t& diagnostic_bytes) {
  // 批量输入共用诊断预算，不能通过拆分文件累积巨量明细。
  for (const auto& d : doc.diagnostics) {
    const std::size_t sizes[]{d.message.size(), name.size(), 256U};
    for (const auto bytes : sizes) {
      if (bytes > detail::kConversionOutputLimit - diagnostic_bytes)
        throw detail::GeometryResourceLimit("诊断超过 256 MiB 输出预算");
      diagnostic_bytes += bytes;
    }
  }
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
    metrics.graphic_count += footprint.lines.size() + footprint.attributes.size() + footprint.keepouts.size();
  }
}

bool has_visible_pin_label(const SymbolIR& symbol, bool names) {
  // 普通循环避开 MSVC 14.29 在嵌套泛型 lambda 中触发的 C1001。
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) {
      if (pin.hidden == true) continue;
      const auto& text = names ? pin.name : pin.number;
      if (text && !text->empty()) return true;
    }
  }
  return false;
}

void report_omitted_symbol_metadata(const SymbolIR& symbol, std::string_view file_name,
                                   CliResult& result, std::size_t& diagnostic_bytes) {
  std::map<std::string_view, std::size_t> counts;
  const auto count = [&](std::string_view category, std::size_t amount) {
    if (amount != 0) counts[category] += amount;
  };
  for (const auto& object : symbol.semantics.objects) {
    count("Depth", object.depth.has_value());
    count("FillLineWidth", object.fill_line_width.has_value());
    count("FillStyle", object.fill_style.has_value());
    count("PinColor", object.pin_color.has_value());
    count("Pin.ElectricalType", object.ground_pin);
    count("Tolerance", object.tolerances.size() * 3);
    count("Attribute", object.attribute_key.has_value() + object.attribute_value.has_value() +
        object.key_visible.has_value() + object.value_visible.has_value());
    count("Pin.Attribute", object.pin_attributes.size());
    count("Purpose", object.purpose && !detail::is_network_purpose(*object.purpose));
    count("Attachment", object.attachment ? 15 : 0);
    count("EmbeddedFont", object.text_definition.size());
    count("TextLayout", object.text_layout.size());
    if (object.symbol_structure) {
      count("SymbolStructure", object.symbol_structure->homogeneous.has_value());
      for (const auto& part : object.symbol_structure->subparts)
        count("SymbolStructure", 1 + part.mode.has_value() + part.shapes.size());
    }
  }
  if (counts.empty()) return;
  std::string fields;
  std::size_t total = 0;
  for (const auto& [category, amount] : counts) {
    if (!fields.empty()) fields += ", ";
    fields += std::string(category) + "=" + std::to_string(amount);
    total += amount;
  }
  const std::string details = ": GSYM省略 " + std::to_string(total) + " 项源字段副本（" + fields +
      "），保留原生符号投影。源字段详情以原DSYM为准";
  // 每根只汇总一次，先检查批量诊断预算，避免长ID随字段数重复展开。
  for (const auto bytes : {file_name.size(), symbol.semantics.root_id.size(), details.size(), std::size_t{256}}) {
    if (bytes > detail::kConversionOutputLimit - diagnostic_bytes)
      throw detail::GeometryResourceLimit("诊断超过 256 MiB 输出预算");
    diagnostic_bytes += bytes;
  }
  std::string message;
  if (!file_name.empty()) message = std::string(file_name) + ": ";
  message += "对象 " + symbol.semantics.root_id + details;
  result.diagnostics.push_back({"warning", "GSYM_METADATA_NOT_EXPORTED", std::move(message), "compatibility"});
}

CliResult convert_symbol(const ConversionRequest& request, std::string_view source, std::string_view input_format,
                         std::string_view output_format) {
  CliResult result;
  result.format_id = std::string(input_format);
  result.kind = "symbol-library";
  result.metrics.source_bytes = request.source_bytes == 0U ? source.size() : request.source_bytes;

  SymbolLibraryIR library;
  std::size_t diagnostic_bytes = 0;
  auto parse_one = [&](std::string_view content, std::string_view file_name) {
    auto full = detail::read_semantic_document(content, false, {request.max_bytes});
    if (!valid_document(full, result, file_name, diagnostic_bytes)) return;
    try {
      SymbolLibraryIR parsed;
      auto package = detail::parse_disa_symbol_package_document(std::move(full.xml), &parsed,
                                                               request.max_curve_segments);
      // 完整源校验已逐附件报告缺失载荷，保留其Source路径和批量文件名，不重复汇总。
      package.diagnostics.erase(std::remove_if(package.diagnostics.begin(), package.diagnostics.end(),
          [](const auto& d) { return d.severity == "warning" && d.code == "ATTACHMENT_SOURCE_UNRESOLVED"; }),
          package.diagnostics.end());
      if (collect_diagnostics(package.diagnostics, result)) {
        if (parsed.symbols.size() != full.roots.size()) {
          unavailable(result, "目标符号数量与源根对象不一致");
          return;
        }
        for (const auto& symbol : parsed.symbols) {
          report_omitted_symbol_metadata(symbol, file_name, result, diagnostic_bytes);
          for (const bool names : {true, false}) {
            const auto& display = names ? symbol.pin_names : symbol.pin_numbers;
            if (display && display->hidden == true) continue;
            if (has_visible_pin_label(symbol, names)) result.diagnostics.push_back({"warning", "PIN_LABEL_POSITION_APPROXIMATED",
                symbol.name + (names ? ": 引脚名称" : ": 引脚编号") +
                "归属原生引脚标签，使用目标布局；源标签位置和旋转不单独投影。", "compatibility"});
          }
        }
        result.metrics.symbol_count += parsed.symbols.size();
        library.symbols.insert(library.symbols.end(), std::make_move_iterator(parsed.symbols.begin()),
                               std::make_move_iterator(parsed.symbols.end()));
      }
    } catch (const detail::GeometryResourceLimit& error) { resource_limit(result, error); }
      catch (const std::bad_alloc&) { throw; }
      catch (const std::exception& error) { unavailable(result, error.what()); }
  };

  if (request.batch_files.empty()) parse_one(source, {});
  else for (const auto& file : request.batch_files) parse_one(file.source, file.file_name);
  if (has_blocking(result.diagnostics) || library.symbols.empty()) {
    if (result.diagnostics.empty()) {
      result.diagnostics.push_back({"blocking", "EMPTY_SYMBOL_LIBRARY", "DISA input contains no symbols.", "parser"});
    }
    return result;
  }
  std::string content;
  try {
    content = serialize_gsym(library);
    validate_s_expr_document(content, detail::conversion_read_limits(content.size()));
  } catch (const detail::GeometryResourceLimit& error) {
    resource_limit(result, error);
    return result;
  } catch (const std::exception& error) {
    result.diagnostics.push_back({"blocking", "GENERATED_GSYM_INVALID", error.what(), "export"});
    return result;
  }
  const std::string base = request.batch_files.empty()
                               ? default_artifact_base(request.input_name, input_format)
                               : request.input_directory_name.value_or("symbols");
  result.artifacts.push_back({base + ".gsym", std::string(output_format), "symbol-library", std::move(content)});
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
  std::size_t diagnostic_bytes = 0;

  auto convert_one = [&](std::string_view content, std::string_view file_name) {
    auto full = detail::read_semantic_document(content, true, {request.max_bytes});
    if (!valid_document(full, result, file_name, diagnostic_bytes)) return;
    DisaFootprintPackage package;
    bool projected = false;
    try {
      package = detail::parse_disa_footprint_package_document(std::move(full.xml), request.max_curve_segments);
      projected = collect_diagnostics(package.diagnostics, result);
    } catch (const detail::GeometryResourceLimit& error) { resource_limit(result, error); }
      catch (const std::bad_alloc&) { throw; }
      catch (const std::exception& error) { unavailable(result, error.what()); }
    const std::string base = default_artifact_base(file_name.empty() ? request.input_name : std::string(file_name), input_format);
    if (!projected) return;
    std::unordered_map<std::string, std::size_t> footprint_indices;
    for (std::size_t i = 0; i < package.ir.footprints.size(); ++i) {
      footprint_indices.emplace(package.ir.footprints[i].id, i);
    }
    for (std::size_t index = 0; index < full.roots.size(); ++index) {
      const auto& root = full.roots[index];
      std::string output;
      const auto found = footprint_indices.find(root.id);
      if (found == footprint_indices.end()) {
        unavailable(result, "目标模型缺少当前封装");
        return;
      }
      FootprintPackageIR one;
      one.footprints.push_back(std::move(package.ir.footprints[found->second]));
      auto exported = export_gftp(one);
      if (!collect_diagnostics(exported.diagnostics, result)) return;
      if (!exported.ok) {
        unavailable(result, "封装导出失败");
        return;
      }
      output = std::move(exported.content);
      fill_footprint_metrics(result.metrics, one);
      if (output.size() > detail::kConversionOutputLimit - output_bytes)
        throw detail::GeometryResourceLimit("单次转换输出总量超过 256 MiB 上限");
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
  if (request.max_curve_segments == 0 || request.max_curve_segments > kMaxCurveSegments)
    return argument_error_result("--max-curve-segments must be in 1..1048576");
  std::size_t input_bytes = request.batch_files.empty() ? source.size() : 0U;
  bool oversized = input_bytes > request.max_bytes;
  for (const auto& file : request.batch_files) {
    if (file.source.size() > request.max_bytes - input_bytes) { oversized = true; break; }
    input_bytes += file.source.size();
  }
  if (oversized) {
    auto result = argument_error_result("DISA input exceeds the requested --max-bytes budget.");
    result.exit_code = 1;
    result.metrics.source_bytes = request.source_bytes == 0 ? input_bytes : request.source_bytes;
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
  } catch (const detail::GeometryResourceLimit& error) {
    CliResult result;
    resource_limit(result, error);
    return result;
  } catch (const std::exception& error) {
    CliResult result;
    result.diagnostics.push_back({"blocking", "CONVERSION_OUTPUT_FAILED", error.what(), "export"});
    return result;
  }
}

}  // namespace disa_converter
