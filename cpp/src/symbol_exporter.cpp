#include "kicad_interop/disa.hpp"
#include "kicad_interop/symbol.hpp"

#include <algorithm>
#include <cctype>
#include <optional>

namespace kicad_interop {
namespace {

enum class PropertyHideMode { Omit, Preserve };
// 这些小构造器只负责从 IR 生成新的 CST，不复制 unknown_entries。需要无损回写时必须走 source_text
// 或 lossless_source 路径，避免把 canonical 重建输出误认为源文件格式保留。
SExprNode atom(std::string value, SExprAtomType type = SExprAtomType::Symbol) {
  SExprNode node;
  node.kind = SExprNodeKind::Atom;
  node.atom_type = type;
  node.value = std::move(value);
  node.raw = node.atom_type == SExprAtomType::String ? "" : node.value;
  return node;
}

SExprNode symbol_atom(std::string value) {
  return atom(std::move(value));
}
SExprNode string_atom(std::string value) {
  return atom(std::move(value), SExprAtomType::String);
}
SExprNode number_atom(double value) {
  return atom(format_s_expr_decimal(value), SExprAtomType::Number);
}
SExprNode bool_atom(bool value) {
  return symbol_atom(value ? "yes" : "no");
}

SExprNode list(std::vector<SExprNode> items) {
  SExprNode node;
  node.kind = SExprNodeKind::List;
  node.items = std::move(items);
  return node;
}

void add_optional(std::vector<SExprNode>& items, std::optional<SExprNode> node) {
  if (node) {
    items.push_back(std::move(*node));
  }
}

std::optional<SExprNode> point_to_list(std::string head, const std::optional<KicadPoint>& point) {
  if (!point) return std::nullopt;
  return list({symbol_atom(std::move(head)), number_atom(point->x), number_atom(point->y)});
}

std::optional<SExprNode> at_to_list(const std::optional<KicadAt>& at) {
  if (!at) return std::nullopt;
  return list({symbol_atom("at"), number_atom(at->x), number_atom(at->y), number_atom(at->rotation)});
}

std::optional<SExprNode> color_to_list(const std::vector<double>& color) {
  if (color.empty()) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom("color")};
  for (const double value : color) items.push_back(number_atom(value));
  return list(std::move(items));
}

std::optional<SExprNode> stroke_to_list(const std::optional<StrokeStyle>& stroke) {
  if (!stroke || (!stroke->width && !stroke->type && stroke->visible != false && stroke->color.empty())) {
    return std::nullopt;
  }
  std::vector<SExprNode> items{symbol_atom("stroke")};
  if (stroke->visible == false) {
    items.push_back(list({symbol_atom("width"), number_atom(0.0)}));
  } else if (stroke->width) {
    items.push_back(list({symbol_atom("width"), number_atom(*stroke->width)}));
  }
  if (stroke->type) items.push_back(list({symbol_atom("type"), symbol_atom(*stroke->type)}));
  add_optional(items, color_to_list(stroke->color));
  return list(std::move(items));
}

std::optional<SExprNode> fill_to_list(const std::optional<FillStyle>& fill) {
  if (!fill || (!fill->type && fill->color.empty())) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom("fill")};
  if (fill->type) items.push_back(list({symbol_atom("type"), symbol_atom(*fill->type)}));
  add_optional(items, color_to_list(fill->color));
  return list(std::move(items));
}

std::optional<SExprNode> font_to_list(const std::optional<TextEffects::Font>& font) {
  if (!font || (!font->size && !font->bold && !font->italic && !font->face)) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom("font")};
  add_optional(items, point_to_list("size", font->size));
  if (font->bold) items.push_back(list({symbol_atom("bold"), bool_atom(*font->bold)}));
  if (font->italic) items.push_back(list({symbol_atom("italic"), bool_atom(*font->italic)}));
  if (font->face) items.push_back(list({symbol_atom("face"), string_atom(*font->face)}));
  return list(std::move(items));
}

std::optional<SExprNode> effects_to_list(const std::optional<TextEffects>& effects) {
  if (!effects) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom("effects")};
  add_optional(items, font_to_list(effects->font));
  if (!effects->justify.empty()) {
    std::vector<SExprNode> justify{symbol_atom("justify")};
    for (const auto& value : effects->justify) justify.push_back(symbol_atom(value));
    items.push_back(list(std::move(justify)));
  }
  if (effects->hidden == true) items.push_back(symbol_atom("hide"));
  return items.size() > 1U ? std::optional<SExprNode>(list(std::move(items))) : std::nullopt;
}

std::optional<SExprNode> pin_display_to_list(std::string head, const std::optional<PinDisplayOptions>& options) {
  if (!options || (!options->hidden && !options->offset)) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom(std::move(head))};
  if (options->hidden) items.push_back(list({symbol_atom("hide"), bool_atom(*options->hidden)}));
  if (options->offset) items.push_back(list({symbol_atom("offset"), number_atom(*options->offset)}));
  return list(std::move(items));
}

std::optional<SExprNode> lossless_to_list(const std::optional<LosslessSemanticSource>& source) {
  // lossless 节点只在跨格式导出时写入；KiCad 原格式回写优先复用源文本，避免在未编辑文件中加入
  // 本工具扩展节点。
  if (!source || source->schema_version.empty() || source->format_id.empty() || source->content.empty()) {
    return std::nullopt;
  }
  return list({
      symbol_atom("kicad_interop_lossless"),
      list({symbol_atom("schema_version"), string_atom(source->schema_version)}),
      list({symbol_atom("format_id"), string_atom(source->format_id)}),
      list({symbol_atom("content"), string_atom(source->content)}),
  });
}

std::optional<SExprNode> pin_text_to_list(std::string head, const std::optional<std::string>& value,
                                          const std::optional<TextEffects>& effects) {
  if (!value) return std::nullopt;
  std::vector<SExprNode> items{symbol_atom(std::move(head)), string_atom(*value)};
  add_optional(items, effects_to_list(effects));
  return list(std::move(items));
}

SExprNode property_to_list(const PropertyIR& property, std::size_t index, PropertyHideMode hide_mode) {
  std::vector<SExprNode> items{symbol_atom("property"), string_atom(property.key), string_atom(property.value)};
  items.push_back(list({symbol_atom("id"), number_atom(static_cast<double>(index))}));
  add_optional(items, at_to_list(property.at));
  auto effects = property.effects;
  if (hide_mode == PropertyHideMode::Preserve) {
    if (property.hidden) items.push_back(list({symbol_atom("hide"), bool_atom(*property.hidden)}));
  } else if (effects) {
    effects->hidden = std::nullopt;
  }
  add_optional(items, effects_to_list(effects));
  return list(std::move(items));
}

SExprNode graphic_to_list(const GraphicItemIR& graphic) {
  const auto& ast = graphic.ast;
  std::vector<SExprNode> items{symbol_atom(ast.kind)};
  if (ast.kind == "rectangle") {
    add_optional(items, point_to_list("start", ast.start));
    add_optional(items, point_to_list("end", ast.end));
  } else if (ast.kind == "polyline" || ast.kind == "bezier") {
    std::vector<SExprNode> pts{symbol_atom("pts")};
    for (const auto& point : ast.points) pts.push_back(*point_to_list("xy", point));
    items.push_back(list(std::move(pts)));
  } else if (ast.kind == "circle") {
    add_optional(items, point_to_list("center", ast.center));
    if (ast.radius) items.push_back(list({symbol_atom("radius"), number_atom(*ast.radius)}));
  } else if (ast.kind == "arc") {
    add_optional(items, point_to_list("start", ast.start));
    add_optional(items, point_to_list("mid", ast.mid));
    add_optional(items, point_to_list("end", ast.end));
  } else if (ast.kind == "text") {
    items.push_back(string_atom(ast.value.value_or("")));
    add_optional(items, at_to_list(ast.at));
  }
  add_optional(items, stroke_to_list(ast.stroke));
  add_optional(items, fill_to_list(ast.fill));
  add_optional(items, effects_to_list(ast.effects));
  return list(std::move(items));
}

SExprNode pin_to_list(const PinIR& pin) {
  std::vector<SExprNode> items{symbol_atom("pin"), symbol_atom(pin.electrical_type), symbol_atom(pin.graphic_style)};
  add_optional(items, at_to_list(pin.at));
  if (pin.length) items.push_back(list({symbol_atom("length"), number_atom(*pin.length)}));
  if (pin.hidden == true) items.push_back(symbol_atom("hide"));
  add_optional(items, pin_text_to_list("name", pin.name, pin.name_effects));
  add_optional(items, pin_text_to_list("number", pin.number, pin.number_effects));
  return list(std::move(items));
}

SExprNode unit_to_list(const SymbolUnitIR& unit) {
  std::vector<SExprNode> items{symbol_atom("symbol"), string_atom(unit.name)};
  for (const auto& graphic : unit.graphics) items.push_back(graphic_to_list(graphic));
  for (const auto& pin : unit.pins) items.push_back(pin_to_list(pin));
  return list(std::move(items));
}

SExprNode symbol_to_list(const SymbolIR& symbol, PropertyHideMode hide_mode) {
  std::vector<SExprNode> items{symbol_atom("symbol"), string_atom(symbol.name)};
  if (symbol.extends_name) items.push_back(list({symbol_atom("extends"), string_atom(*symbol.extends_name)}));
  add_optional(items, pin_display_to_list("pin_names", symbol.pin_names));
  add_optional(items, pin_display_to_list("pin_numbers", symbol.pin_numbers));
  items.push_back(list({symbol_atom("in_bom"), bool_atom(true)}));
  items.push_back(list({symbol_atom("on_board"), bool_atom(true)}));
  for (std::size_t index = 0; index < symbol.properties.size(); ++index) {
    items.push_back(property_to_list(symbol.properties[index], index, hide_mode));
  }
  for (const auto& unit : symbol.units) items.push_back(unit_to_list(unit));
  return list(std::move(items));
}

std::string serialize_from_ir(const SymbolLibraryIR& library, std::string_view root_token,
                              std::string_view default_generator, bool trailing_newline,
                              const std::optional<LosslessSemanticSource>& lossless_source = std::nullopt,
                              PropertyHideMode hide_mode = PropertyHideMode::Omit) {
  // 从 IR 构造的是受支持语义的 canonical 输出，适合导出和转换；它不承诺保留 KiCad 未知字段、
  // 原始字段顺序或 GUI 格式化细节。
  std::vector<SExprNode> root{symbol_atom(std::string(root_token))};
  root.push_back(list({symbol_atom("version"), number_atom(library.version.value_or(20211014.0))}));
  root.push_back(list({symbol_atom("generator"), symbol_atom(std::string(default_generator))}));
  if (library.generator_version) {
    root.push_back(list({symbol_atom("generator_version"), string_atom(*library.generator_version)}));
  }
  add_optional(root, lossless_to_list(lossless_source));
  for (const auto& symbol : library.symbols) root.push_back(symbol_to_list(symbol, hide_mode));
  return print_s_expr_document({.expressions = {list(std::move(root))}}, {.trailing_newline = trailing_newline});
}

std::string apply_trailing_newline_policy(std::string text, bool trailing_newline) {
  while (!trailing_newline && !text.empty() && (text.back() == '\n' || text.back() == '\r')) {
    text.pop_back();
  }
  if (trailing_newline && (text.empty() || text.back() != '\n')) {
    text.push_back('\n');
  }
  return text;
}

std::string sanitize_base_name(std::string name) {
  // 这里仅做 artifact 默认名的保守清洗，保证自动命名大致可用；真正的 Windows 文件名 guardrail
  // 仍在 CLI 写盘前统一强校验。
  if (name.empty()) name = "symbol-library";
  for (char& ch : name) {
    const auto byte = static_cast<unsigned char>(ch);
    if (!std::isalnum(byte) && ch != '-' && ch != '_' && ch != '.') {
      ch = '_';
    }
  }
  name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
  return name.empty() ? "symbol-library" : name;
}

std::string artifact_base_name(const SymbolLibraryIR& ir, const std::optional<std::string>& requested) {
  if (requested) return sanitize_base_name(*requested);
  return sanitize_base_name(ir.symbols.empty() ? "symbol-library" : ir.symbols.front().name);
}

SymbolExportDiagnostic blocking(std::string code, std::string message) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .category = "export"};
}

bool has_unsupported_control_character(std::string_view value) {
  for (const char ch : value) {
    const auto byte = static_cast<unsigned char>(ch);
    if ((byte < 0x20U && ch != '\n' && ch != '\r' && ch != '\t') || byte == 0x7fU) return true;
  }
  return false;
}

std::optional<std::string> control_path_in_effects(const std::optional<TextEffects>& effects, const std::string& path) {
  if (!effects) return std::nullopt;
  if (effects->font && effects->font->face && has_unsupported_control_character(*effects->font->face)) {
    return path + ".font.face";
  }
  for (std::size_t index = 0; index < effects->justify.size(); ++index) {
    if (has_unsupported_control_character(effects->justify[index])) {
      return path + ".justify[" + std::to_string(index) + "]";
    }
  }
  return std::nullopt;
}

std::optional<std::string> first_unsupported_kicad_string_path(const SymbolLibraryIR& ir) {
  for (std::size_t symbol_index = 0; symbol_index < ir.symbols.size(); ++symbol_index) {
    const auto& symbol = ir.symbols[symbol_index];
    const std::string symbol_path = "$.symbols[" + std::to_string(symbol_index) + "]";
    if (has_unsupported_control_character(symbol.name)) return symbol_path + ".name";
    if (symbol.extends_name && has_unsupported_control_character(*symbol.extends_name)) {
      return symbol_path + ".extends";
    }
    for (std::size_t property_index = 0; property_index < symbol.properties.size(); ++property_index) {
      const auto& property = symbol.properties[property_index];
      const std::string property_path = symbol_path + ".properties[" + std::to_string(property_index) + "]";
      if (has_unsupported_control_character(property.key)) return property_path + ".key";
      if (has_unsupported_control_character(property.value)) return property_path + ".value";
      if (const auto path = control_path_in_effects(property.effects, property_path + ".effects")) return path;
    }
    for (std::size_t unit_index = 0; unit_index < symbol.units.size(); ++unit_index) {
      const auto& unit = symbol.units[unit_index];
      const std::string unit_path = symbol_path + ".units[" + std::to_string(unit_index) + "]";
      if (has_unsupported_control_character(unit.name)) return unit_path + ".name";
      for (std::size_t graphic_index = 0; graphic_index < unit.graphics.size(); ++graphic_index) {
        const auto& graphic = unit.graphics[graphic_index].ast;
        const std::string graphic_path = unit_path + ".graphics[" + std::to_string(graphic_index) + "]";
        if (graphic.value && has_unsupported_control_character(*graphic.value)) return graphic_path + ".value";
        if (const auto path = control_path_in_effects(graphic.effects, graphic_path + ".effects")) return path;
      }
      for (std::size_t pin_index = 0; pin_index < unit.pins.size(); ++pin_index) {
        const auto& pin = unit.pins[pin_index];
        const std::string pin_path = unit_path + ".pins[" + std::to_string(pin_index) + "]";
        if (pin.name && has_unsupported_control_character(*pin.name)) return pin_path + ".name";
        if (pin.number && has_unsupported_control_character(*pin.number)) return pin_path + ".number";
        if (const auto path = control_path_in_effects(pin.name_effects, pin_path + ".nameEffects")) return path;
        if (const auto path = control_path_in_effects(pin.number_effects, pin_path + ".numberEffects")) return path;
      }
    }
  }
  return std::nullopt;
}

}  // namespace

std::string serialize_kicad_symbol_library(const SymbolLibraryAst& library, const SymbolLibraryIR& ir,
                                           bool trailing_newline) {
  if (library.lossless_source && library.lossless_source->format_id == "kicad-symbol-lib") {
    return apply_trailing_newline_policy(library.lossless_source->content, trailing_newline);
  }
  // 只有原始 KiCad root 的 source_text 能直接回写为 KiCad 文件；GSch 转 KiCad 必须重建 root token，
  // 否则会把 GSch 根节点原样伪装成 KiCad artifact。
  if (library.root_token == "kicad_symbol_lib" && !library.source.source_text.empty()) {
    return apply_trailing_newline_policy(library.source.source_text, trailing_newline);
  }
  return serialize_from_ir(ir, "kicad_symbol_lib", "kicad_symbol_toolkit_cpp", trailing_newline,
                           library.lossless_source);
}

std::string serialize_kicad_symbol_library_from_ir(const SymbolLibraryIR& library, bool trailing_newline) {
  return serialize_from_ir(library, "kicad_symbol_lib", "kicad_symbol_toolkit_cpp", trailing_newline);
}

std::string serialize_gsch_symbol_library_from_ir(const SymbolLibraryIR& library, bool trailing_newline) {
  return serialize_from_ir(library, "gsch_symbol_lib", "gsch_symbol_toolkit_cpp", trailing_newline);
}

std::string serialize_kicad_symbol_library_lossless_from_ir(const SymbolLibraryIR& library, bool trailing_newline) {
  return serialize_from_ir(library, "kicad_symbol_lib", "kicad_symbol_toolkit_cpp", trailing_newline, std::nullopt,
                           PropertyHideMode::Preserve);
}
std::string serialize_gsch_symbol_library_lossless_from_ir(const SymbolLibraryIR& library, bool trailing_newline) {
  return serialize_from_ir(library, "gsch_symbol_lib", "gsch_symbol_toolkit_cpp", trailing_newline, std::nullopt,
                           PropertyHideMode::Preserve);
}

SymbolExportResult export_symbol_artifacts(const SymbolLibraryAst& ast, const SymbolLibraryIR& ir,
                                           const SymbolExportOptions& options) {
  SymbolExportResult result;
  const auto base = artifact_base_name(ir, options.filename);
  // 每个生成的 S-expression artifact 都立即 reparse，作为 exporter 内部的最低回归门；不能让 stdout
  // 交付一个语法已损坏但 result.ok=true 的文件。
  for (const auto& format : options.formats) {
    if (format == "symbol-ir-json") {
      result.artifacts.push_back({base + ".json", format, "symbol-library",
                                  serialize_symbol_library_json(ir, options.space, options.trailing_newline)});
    } else if (format == "kicad-symbol-lib") {
      if (const auto path = first_unsupported_kicad_string_path(ir)) {
        result.diagnostics.push_back(blocking(
            "UNSUPPORTED_CONTROL_CHARACTER", "KiCad symbol export cannot safely encode control character at " + *path));
        continue;
      }
      const auto content = serialize_kicad_symbol_library(ast, ir, options.trailing_newline);
      (void)parse_s_expr_document(content);
      result.artifacts.push_back({base + ".kicad_sym", format, "symbol-library", content});
    } else if (format == "gsch-symbol-lib") {
      const auto unsupported = find_unsupported_gsch_unknown_entries(ast);
      if (!unsupported.empty() && !options.lossless_source) {
        result.diagnostics.push_back(
            blocking("UNSUPPORTED_EXPORT", "GSch export would drop unsupported unknown symbol-library entries."));
        continue;
      }
      const auto content = serialize_from_ir(ir, "gsch_symbol_lib", "gsch_symbol_toolkit_cpp", options.trailing_newline,
                                             options.lossless_source);
      (void)parse_s_expr_document(content);
      result.artifacts.push_back({base + ".gsch_sym", format, "symbol-library", content});
    } else if (format == "disa-json-dsym" || format == "disa-xml-dsym") {
      const auto disa = export_disa_symbol_artifacts(ir, options, format);
      result.diagnostics.insert(result.diagnostics.end(), disa.diagnostics.begin(), disa.diagnostics.end());
      result.artifacts.insert(result.artifacts.end(), disa.artifacts.begin(), disa.artifacts.end());
    } else {
      result.diagnostics.push_back(blocking("UNSUPPORTED_EXPORT", "Unsupported symbol export format: " + format));
    }
  }
  result.ok = std::none_of(result.diagnostics.begin(), result.diagnostics.end(),
                           [](const auto& diagnostic) { return diagnostic.severity == "blocking"; });
  return result;
}

}  // namespace kicad_interop
