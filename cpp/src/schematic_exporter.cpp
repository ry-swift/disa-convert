#include "kicad_interop/schematic.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>

namespace kicad_interop {
namespace {
// schematic exporter 当前以 source-preserving 回写为主：有原文就直接返回原文；必须重排时只用摘要
// 验证防止支持节点数量和关键元数据明显变化，不声称已经完成完整 net 语义 diff。
std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
  if (trailing_newline && (text.empty() || text.back() != '\n')) text.push_back('\n');
  return text;
}
std::string sanitize_schematic_base_name(std::string name) {
  if (name.empty()) name = "schematic";
  for (char& ch : name) {
    const auto byte = static_cast<unsigned char>(ch);
    if (!std::isalnum(byte) && ch != '-' && ch != '_' && ch != '.') ch = '_';
  }
  name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
  return name.empty() ? "schematic" : name;
}
std::string schematic_artifact_base_name(const KicadSchematicAst& ast, const SchematicExportOptions& options) {
  if (options.filename) return sanitize_schematic_base_name(*options.filename);
  return sanitize_schematic_base_name(ast.uuid.value_or("schematic"));
}
SchematicExportDiagnostic blocking(std::string code, std::string message) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .category = "export"};
}
struct SchematicSummary {
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<std::string> uuid;
  std::size_t lib_symbols = 0;
  std::size_t symbols = 0;
  std::size_t wires = 0;
  std::size_t buses = 0;
  std::size_t bus_entries = 0;
  std::size_t junctions = 0;
  std::size_t no_connects = 0;
  std::size_t labels = 0;
  std::size_t global_labels = 0;
  std::size_t hierarchical_labels = 0;
  std::size_t sheets = 0;
  std::size_t sheet_paths = 0;
};
SchematicSummary summarize(const KicadSchematicAst& ast) {
  return {.version = ast.version,
          .generator = ast.generator,
          .uuid = ast.uuid,
          .lib_symbols = ast.lib_symbols.symbols.size(),
          .symbols = ast.symbols.size(),
          .wires = ast.wires.size(),
          .buses = ast.buses.size(),
          .bus_entries = ast.bus_entries.size(),
          .junctions = ast.junctions.size(),
          .no_connects = ast.no_connects.size(),
          .labels = ast.labels.size(),
          .global_labels = ast.global_labels.size(),
          .hierarchical_labels = ast.hierarchical_labels.size(),
          .sheets = ast.sheets.size(),
          .sheet_paths = ast.sheet_instances.paths.size()};
}
bool same_summary(const SchematicSummary& before, const SchematicSummary& after) {
  return before.version == after.version && before.generator == after.generator && before.uuid == after.uuid &&
         before.lib_symbols == after.lib_symbols && before.symbols == after.symbols &&
         before.wires == after.wires && before.buses == after.buses && before.bus_entries == after.bus_entries &&
         before.junctions == after.junctions && before.no_connects == after.no_connects &&
         before.labels == after.labels && before.global_labels == after.global_labels &&
         before.hierarchical_labels == after.hierarchical_labels && before.sheets == after.sheets &&
         before.sheet_paths == after.sheet_paths;
}
}  // namespace

std::string serialize_kicad_schematic(const KicadSchematicAst& schematic, bool trailing_newline) {
  if (schematic.root_token == "kicad_sch" && !schematic.source.source_text.empty()) {
    return apply_trailing_newline_policy(schematic.source.source_text, trailing_newline);
  }
  return print_s_expr_document({.expressions = {schematic.source_node}},
                               {.trailing_newline = trailing_newline, .style = SExprPrintStyle::Kicad});
}

SchematicExportResult export_schematic_artifacts(const KicadSchematicAst& ast, const SchematicIR& ir,
                                                 const SchematicExportOptions& options) {
  SchematicExportResult result;
  const auto base = schematic_artifact_base_name(ast, options);
  const auto before = summarize(ast);
  // summary gate 是当前阶段的最低安全线：可以阻断明显丢节点或改元数据，但不能替代未来 schematic
  // semantic diff。因此 command 层仍拒绝 --compare-source。
  for (const auto& format : options.formats) {
    if (format == "schematic-ir-json") {
      result.artifacts.push_back({base + ".json", format, "schematic",
                                  serialize_schematic_ir_json(ir, options.space, options.trailing_newline)});
    } else if (format == "kicad-schematic") {
      const auto content = serialize_kicad_schematic(ast, options.trailing_newline);
      try {
        const auto reparsed = parse_kicad_schematic(parse_s_expr_document(content));
        if (!same_summary(before, summarize(reparsed))) {
          result.diagnostics.push_back(blocking("SCHEMATIC_SEMANTIC_MISMATCH",
                                                "Generated schematic artifact changed supported semantic summary."));
          continue;
        }
      } catch (const SExprParseError& error) {
        result.diagnostics.push_back(blocking("SCHEMATIC_SEMANTIC_MISMATCH", error.message()));
        continue;
      }
      result.artifacts.push_back({base + ".kicad_sch", format, "schematic", content});
    } else {
      result.diagnostics.push_back(
          blocking("UNSUPPORTED_SCHEMATIC_EXPORT", "Unsupported schematic export format: " + format));
    }
  }
  result.ok = std::none_of(result.diagnostics.begin(), result.diagnostics.end(), [](const auto& diagnostic) {
    return diagnostic.severity == "blocking";
  });
  return result;
}

}  // namespace kicad_interop
