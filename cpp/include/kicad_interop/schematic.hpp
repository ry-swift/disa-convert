#pragma once

#include "kicad_interop/symbol.hpp"

#include <optional>
#include <string>
#include <vector>

namespace kicad_interop {

// Schematic AST 覆盖 KiCad 原理图中当前导出矩阵支持的节点，并沿用 symbol.hpp 的 UnknownKiCadEntry。
// 当前阶段 native 导出仍优先走 source_node/source_text 保真路径；IR 主要服务稳定 JSON 投影和导出摘要
// 验证，不代表完整 netlist 或 ERC 语义模型。
struct SchematicSourceRef {
  SourceSpan span;
  std::string source_text;
};

struct SchematicLibrarySymbolsAst {
  std::vector<SymbolAst> symbols;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSymbolPinAst {
  std::string number;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicPathInstanceAst {
  std::string path;
  std::optional<std::string> reference;
  std::optional<double> unit;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicProjectInstanceAst {
  std::string name;
  std::vector<SchematicPathInstanceAst> paths;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicInstancesAst {
  std::vector<SchematicProjectInstanceAst> projects;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSymbolInstanceAst {
  std::string lib_id;
  std::optional<KicadAt> at;
  std::optional<double> unit;
  std::optional<double> body_style;
  std::optional<bool> exclude_from_sim;
  std::optional<bool> in_bom;
  std::optional<bool> on_board;
  std::optional<bool> in_pos_files;
  std::optional<bool> dnp;
  std::optional<bool> fields_autoplaced;
  std::optional<std::string> uuid;
  std::vector<SymbolPropertyAst> properties;
  std::vector<SchematicSymbolPinAst> pins;
  std::optional<SchematicInstancesAst> instances;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicWireAst {
  std::vector<KicadPoint> points;
  std::optional<StrokeStyle> stroke;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

using SchematicBusAst = SchematicWireAst;

struct SchematicBusEntryAst {
  std::optional<KicadAt> at;
  std::optional<KicadPoint> size;
  std::optional<StrokeStyle> stroke;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicJunctionAst {
  std::optional<KicadAt> at;
  std::optional<double> diameter;
  std::vector<double> color;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicNoConnectAst {
  std::optional<KicadAt> at;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicLabelAst {
  std::string text;
  std::optional<KicadAt> at;
  std::optional<bool> fields_autoplaced;
  std::optional<TextEffects> effects;
  std::vector<SymbolPropertyAst> properties;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicGlobalLabelAst : SchematicLabelAst {
  std::optional<std::string> shape;
};

struct SchematicHierarchicalLabelAst : SchematicLabelAst {
  std::optional<std::string> shape;
};

struct SchematicSheetPathInstanceAst {
  std::string path;
  std::optional<std::string> page;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSheetProjectInstanceAst {
  std::string name;
  std::vector<SchematicSheetPathInstanceAst> paths;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSheetInstancesAst {
  std::vector<SchematicSheetPathInstanceAst> paths;
  std::vector<SchematicSheetProjectInstanceAst> projects;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSheetPinAst {
  std::string name;
  std::string electrical_type;
  std::optional<KicadAt> at;
  std::optional<TextEffects> effects;
  std::optional<std::string> uuid;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct SchematicSheetAst {
  std::optional<KicadAt> at;
  std::optional<KicadPoint> size;
  std::optional<bool> fields_autoplaced;
  std::optional<StrokeStyle> stroke;
  std::optional<FillStyle> fill;
  std::optional<std::string> uuid;
  std::vector<SymbolPropertyAst> properties;
  std::vector<SchematicSheetPinAst> pins;
  std::optional<SchematicSheetInstancesAst> instances;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
};

struct KicadSchematicAst {
  std::string root_token;
  std::string format_id;
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<std::string> generator_version;
  std::optional<std::string> uuid;
  std::optional<std::string> paper;
  std::optional<bool> embedded_fonts;
  SchematicLibrarySymbolsAst lib_symbols;
  std::vector<SchematicSymbolInstanceAst> symbols;
  std::vector<SchematicWireAst> wires;
  std::vector<SchematicBusAst> buses;
  std::vector<SchematicBusEntryAst> bus_entries;
  std::vector<SchematicJunctionAst> junctions;
  std::vector<SchematicNoConnectAst> no_connects;
  std::vector<SchematicLabelAst> labels;
  std::vector<SchematicGlobalLabelAst> global_labels;
  std::vector<SchematicHierarchicalLabelAst> hierarchical_labels;
  std::vector<SchematicSheetAst> sheets;
  SchematicSheetInstancesAst sheet_instances;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SchematicSourceRef source;
  SExprNode source_node;
};

// Schematic IR 使用 uuid 优先、输入顺序索引兜底的稳定 id，便于 PC 侧比对和日志定位。它不是完整
// KiCad netlist 或 ERC 模型，连接语义仍限制在当前已覆盖节点的可读摘要。
struct SchematicSymbolPinIR {
  std::string number;
  std::optional<std::string> uuid;
};

struct SchematicPathInstanceIR {
  std::string path;
  std::optional<std::string> reference;
  std::optional<double> unit;
};

struct SchematicProjectInstanceIR {
  std::string name;
  std::vector<SchematicPathInstanceIR> paths;
};

struct SchematicInstancesIR {
  std::vector<SchematicProjectInstanceIR> projects;
};

struct SchematicSymbolInstanceIR {
  std::string id;
  std::string lib_id;
  std::optional<KicadAt> at;
  std::optional<double> unit;
  std::optional<double> body_style;
  std::optional<std::string> uuid;
  std::vector<PropertyIR> properties;
  std::vector<SchematicSymbolPinIR> pins;
  std::optional<SchematicInstancesIR> instances;
};

struct SchematicPolylineIR {
  std::string id;
  std::vector<KicadPoint> points;
  std::optional<StrokeStyle> stroke;
  std::optional<std::string> uuid;
};

using SchematicWireIR = SchematicPolylineIR;
using SchematicBusIR = SchematicPolylineIR;

struct SchematicBusEntryIR {
  std::string id;
  std::optional<KicadAt> at;
  std::optional<KicadPoint> size;
  std::optional<StrokeStyle> stroke;
  std::optional<std::string> uuid;
};

struct SchematicJunctionIR {
  std::string id;
  std::optional<KicadAt> at;
  std::optional<double> diameter;
  std::vector<double> color;
  std::optional<std::string> uuid;
};

struct SchematicNoConnectIR {
  std::string id;
  std::optional<KicadAt> at;
  std::optional<std::string> uuid;
};

struct SchematicLabelIR {
  std::string id;
  std::string text;
  std::optional<KicadAt> at;
  std::optional<bool> fields_autoplaced;
  std::optional<TextEffects> effects;
  std::vector<PropertyIR> properties;
  std::optional<std::string> uuid;
};

struct SchematicGlobalLabelIR : SchematicLabelIR {
  std::optional<std::string> shape;
};

struct SchematicHierarchicalLabelIR : SchematicLabelIR {
  std::optional<std::string> shape;
};

struct SchematicSheetPathInstanceIR {
  std::string id;
  std::string path;
  std::optional<std::string> page;
};

struct SchematicSheetProjectInstanceIR {
  std::string name;
  std::vector<SchematicSheetPathInstanceIR> paths;
};

struct SchematicSheetInstancesIR {
  std::vector<SchematicSheetPathInstanceIR> paths;
  std::vector<SchematicSheetProjectInstanceIR> projects;
};

struct SchematicSheetPinIR {
  std::string id;
  std::string name;
  std::string electrical_type;
  std::optional<KicadAt> at;
  std::optional<TextEffects> effects;
  std::optional<std::string> uuid;
};

struct SchematicSheetIR {
  std::string id;
  std::optional<KicadAt> at;
  std::optional<KicadPoint> size;
  std::optional<bool> fields_autoplaced;
  std::optional<StrokeStyle> stroke;
  std::optional<FillStyle> fill;
  std::optional<std::string> uuid;
  std::vector<PropertyIR> properties;
  std::vector<SchematicSheetPinIR> pins;
  std::optional<SchematicSheetInstancesIR> instances;
};

struct SchematicIR {
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<std::string> generator_version;
  std::optional<std::string> uuid;
  std::optional<std::string> paper;
  std::optional<bool> embedded_fonts;
  std::vector<SymbolIR> lib_symbols;
  std::vector<SchematicSymbolInstanceIR> symbols;
  std::vector<SchematicWireIR> wires;
  std::vector<SchematicBusIR> buses;
  std::vector<SchematicBusEntryIR> bus_entries;
  std::vector<SchematicJunctionIR> junctions;
  std::vector<SchematicNoConnectIR> no_connects;
  std::vector<SchematicLabelIR> labels;
  std::vector<SchematicGlobalLabelIR> global_labels;
  std::vector<SchematicHierarchicalLabelIR> hierarchical_labels;
  std::vector<SchematicSheetIR> sheets;
  SchematicSheetInstancesIR sheet_instances;
};

struct SchematicExportArtifact {
  std::string filename;
  std::string format_id;
  std::string kind;
  std::string content;
};

struct SchematicExportDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string category;
};

struct SchematicExportOptions {
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  int space = 2;
  bool trailing_newline = true;
};

struct SchematicExportResult {
  bool ok = false;
  std::vector<SchematicExportArtifact> artifacts;
  std::vector<SchematicExportDiagnostic> diagnostics;
};

KicadSchematicAst parse_kicad_schematic(const SExprDocument& document);
SchematicIR to_schematic_ir(const KicadSchematicAst& schematic);
std::string serialize_schematic_ir_json(const SchematicIR& schematic, int space = 2,
                                        bool trailing_newline = true);
std::string serialize_kicad_schematic(const KicadSchematicAst& schematic, bool trailing_newline = true);
SchematicExportResult export_schematic_artifacts(const KicadSchematicAst& ast, const SchematicIR& ir,
                                                 const SchematicExportOptions& options);

}  // namespace kicad_interop
