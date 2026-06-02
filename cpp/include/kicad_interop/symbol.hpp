#pragma once

#include "kicad_interop/sexpr.hpp"

#include <optional>
#include <string>
#include <vector>

namespace kicad_interop {

struct UnknownKiCadEntry {
  std::string head;
  // 未知字段必须保留原始 CST，后续 exporter 才能在未理解新 KiCad/GSch 语义时避免静默丢失。
  SExprNode source;
};

struct KicadPoint {
  double x = 0.0;
  double y = 0.0;
};

struct KicadAt {
  double x = 0.0;
  double y = 0.0;
  double rotation = 0.0;
};

struct TextEffects {
  struct Font {
    std::optional<KicadPoint> size;
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<std::string> face;
  };

  std::optional<Font> font;
  std::vector<std::string> justify;
  std::optional<bool> hidden;
  std::vector<UnknownKiCadEntry> unknown_entries;
};

struct StrokeStyle {
  std::optional<double> width;
  std::optional<std::string> type;
  std::vector<double> color;
  std::vector<UnknownKiCadEntry> unknown_entries;
};

struct FillStyle {
  std::optional<std::string> type;
  std::vector<double> color;
  std::vector<UnknownKiCadEntry> unknown_entries;
};

struct PinDisplayOptions {
  std::optional<bool> hidden;
  std::optional<double> offset;
  std::vector<UnknownKiCadEntry> unknown_entries;
};

struct SymbolSourceRef {
  SourceSpan span;
  std::string source_text;
};

struct SymbolPropertyAst {
  std::string key;
  std::string value;
  std::optional<KicadAt> at;
  std::optional<bool> show_name;
  std::optional<bool> do_not_autoplace;
  std::optional<bool> hidden;
  std::optional<TextEffects> effects;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct SymbolGraphicAst {
  std::string kind;
  std::optional<KicadPoint> start;
  std::optional<KicadPoint> end;
  std::optional<KicadPoint> center;
  std::optional<KicadPoint> mid;
  std::optional<double> radius;
  std::vector<KicadPoint> points;
  std::optional<std::string> value;
  std::optional<KicadAt> at;
  std::optional<StrokeStyle> stroke;
  std::optional<FillStyle> fill;
  std::optional<TextEffects> effects;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct SymbolPinAst {
  std::string electrical_type;
  std::string graphic_style;
  std::optional<KicadAt> at;
  std::optional<double> length;
  std::optional<bool> hidden;
  std::optional<std::string> name;
  std::optional<TextEffects> name_effects;
  std::optional<std::string> number;
  std::optional<TextEffects> number_effects;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct SymbolUnitAst {
  std::string name;
  std::vector<SymbolGraphicAst> graphics;
  std::vector<SymbolPinAst> pins;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct SymbolAst {
  std::string name;
  std::optional<std::string> extends_name;
  std::optional<PinDisplayOptions> pin_names;
  std::optional<PinDisplayOptions> pin_numbers;
  std::optional<bool> exclude_from_sim;
  std::optional<bool> in_bom;
  std::optional<bool> on_board;
  std::optional<bool> in_pos_files;
  std::optional<bool> duplicate_pin_numbers_are_jumpers;
  std::optional<bool> embedded_fonts;
  std::vector<SymbolPropertyAst> properties;
  std::vector<SymbolGraphicAst> graphics;
  std::vector<SymbolPinAst> pins;
  std::vector<SymbolUnitAst> units;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct SymbolLibraryAst {
  std::string root_token;
  std::string format_id;
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<std::string> generator_version;
  std::vector<SymbolAst> symbols;
  std::vector<UnknownKiCadEntry> unknown_entries;
  SymbolSourceRef source;
};

struct PropertyIR {
  std::string id;
  std::string key;
  std::string value;
  std::optional<KicadAt> at;
  std::optional<bool> hidden;
  std::optional<TextEffects> effects;
};

struct GraphicItemIR {
  std::string id;
  std::string kind;
  SymbolGraphicAst ast;
};

struct PinIR {
  std::string id;
  std::string electrical_type;
  std::string graphic_style;
  std::optional<KicadAt> at;
  std::optional<double> length;
  std::optional<bool> hidden;
  std::optional<std::string> name;
  std::optional<std::string> number;
  std::optional<TextEffects> name_effects;
  std::optional<TextEffects> number_effects;
};

struct SymbolUnitIR {
  std::string id;
  std::string name;
  std::vector<GraphicItemIR> graphics;
  std::vector<PinIR> pins;
};

struct SymbolIR {
  std::string id;
  std::string name;
  std::optional<std::string> extends_name;
  std::vector<PropertyIR> properties;
  std::vector<SymbolUnitIR> units;
  std::optional<PinDisplayOptions> pin_names;
  std::optional<PinDisplayOptions> pin_numbers;
};

struct SymbolLibraryIR {
  std::optional<double> version;
  std::optional<std::string> generator;
  std::optional<std::string> generator_version;
  std::vector<SymbolIR> symbols;
};

struct SymbolExportArtifact {
  std::string filename;
  std::string format_id;
  std::string kind;
  std::string content;
};

struct SymbolExportDiagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string category;
};

struct SymbolExportOptions {
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  int space = 2;
  bool trailing_newline = true;
};

struct SymbolExportResult {
  bool ok = false;
  std::vector<SymbolExportArtifact> artifacts;
  std::vector<SymbolExportDiagnostic> diagnostics;
};

struct SymbolSemanticChange {
  std::string path;
  std::string before;
  std::string after;
};

SymbolLibraryAst parse_symbol_library(const SExprDocument& document);
SymbolLibraryIR to_symbol_library_ir(const SymbolLibraryAst& library);
std::string serialize_symbol_library_json(const SymbolLibraryIR& library, int space = 2,
                                          bool trailing_newline = true);
std::string serialize_kicad_symbol_library(const SymbolLibraryAst& library, const SymbolLibraryIR& ir,
                                           bool trailing_newline = true);
std::string serialize_kicad_symbol_library_from_ir(const SymbolLibraryIR& library, bool trailing_newline = true);
std::string serialize_gsch_symbol_library_from_ir(const SymbolLibraryIR& library, bool trailing_newline = true);
std::vector<std::string> find_unsupported_gsch_unknown_entries(const SymbolLibraryAst& library);
SymbolExportResult export_symbol_artifacts(const SymbolLibraryAst& ast, const SymbolLibraryIR& ir,
                                           const SymbolExportOptions& options);
std::vector<SymbolSemanticChange> diff_symbol_library_semantics(const SymbolLibraryIR& before,
                                                                const SymbolLibraryIR& after);

}  // namespace kicad_interop
