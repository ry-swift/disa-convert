#include "kicad_interop/disa.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace kicad_interop {
namespace {

constexpr double kPi = 3.14159265358979323846;

// DISA -> KiCad 电气类型映射采用保守默认：未知类型落到 unspecified。这样不会把外部未识别类型
// 错误提升为 power/input 等更强语义。
std::string encode_id_component(std::string value) {
  std::string out;
  for (const char ch : value) {
    if (ch == '/')
      out += "%2F";
    else
      out.push_back(ch);
  }
  return out;
}

std::string lower_ascii(std::string value) {
  for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

std::string trim_lower_ascii(std::string_view value) {
  std::size_t first = 0;
  while (first < value.size() && std::isspace(static_cast<unsigned char>(value[first]))) ++first;
  std::size_t last = value.size();
  while (last > first && std::isspace(static_cast<unsigned char>(value[last - 1U]))) --last;
  return lower_ascii(std::string(value.substr(first, last - first)));
}

bool is_no_connect_pin_name(std::string_view name) {
  const auto normalized = trim_lower_ascii(name);
  return normalized == "nc" || normalized == "no_connect" || normalized == "no connect";
}

bool equals_ascii_ci(std::string_view left, std::string_view right) {
  return trim_lower_ascii(left) == trim_lower_ascii(right);
}

std::string kicad_fill_type(std::string_view disa_fill_style) {
  if (equals_ascii_ci(disa_fill_style, "None")) return "none";
  // KiCad 符号库只接受 none/outline/background；DISA Solid 表示随线色实填充，
  // 对应到 KiCad canonical fill 时使用 outline，避免导出非法的 solid 枚举。
  if (equals_ascii_ci(disa_fill_style, "Solid")) return "outline";
  return lower_ascii(std::string(disa_fill_style));
}

std::string kicad_electrical_type(std::string_view disa, std::string_view pin_name) {
  if (disa == "Input") return "input";
  if (disa == "Output") return "output";
  if (disa == "Bidirectional") return "bidirectional";
  if (disa == "ThreeState") return "tri_state";
  if (disa == "Passive") return "passive";
  if (disa == "OpenCollector") return "open_collector";
  if (disa == "OpenEmitter") return "open_emitter";
  if (disa == "Power") return "power_in";
  if (disa == "Undefined" && is_no_connect_pin_name(pin_name)) return "no_connect";
  return "unspecified";
}

std::string kicad_pin_graphic_style(std::string_view disa_pin_shape) {
  if (equals_ascii_ci(disa_pin_shape, "Dot")) return "inverted";
  return "line";
}

template <typename Record>
std::unordered_map<std::string, const Record*> by_id(const std::vector<Record>& records) {
  std::unordered_map<std::string, const Record*> result;
  for (const auto& record : records) {
    if (!record.id.empty()) result.emplace(record.id, &record);
  }
  return result;
}

struct DisaSymbolMaps {
  std::unordered_map<std::string, const DisaPinRecord*> pins;
  std::unordered_map<std::string, const DisaSymbolAttributeRecord*> attributes;
  std::unordered_map<std::string, const DisaFontDefinitionRecord*> fonts;
  std::unordered_map<std::string, const DisaSymbolTextRecord*> texts;
  std::unordered_map<std::string, const DisaSymbolTextShapeRecord*> symbol_texts;
  std::unordered_map<std::string, const DisaSymbolShapeRecord*> symbol_shapes;
  std::unordered_map<std::string, const DisaSymbolLineSegmentRecord*> line_segments;
  std::unordered_map<std::string, const DisaSymbolPolycurveRecord*> polycurves;
  std::unordered_map<std::string, const DisaSymbolCircleRecord*> circles;
  std::unordered_map<std::string, const DisaSymbolArcRecord*> arcs;
  std::unordered_map<std::string, const DisaSymbolRectangleRecord*> rectangles;
};

DisaSymbolMaps maps_for_package(const DisaSymbolPackage& package) {
  return {.pins = by_id(package.pins),
          .attributes = by_id(package.attributes),
          .fonts = by_id(package.font_definitions),
          .texts = by_id(package.texts),
          .symbol_texts = by_id(package.symbol_texts),
          .symbol_shapes = by_id(package.symbol_shapes),
          .line_segments = by_id(package.line_segments),
          .polycurves = by_id(package.polycurves),
          .circles = by_id(package.circles),
          .arcs = by_id(package.arcs),
          .rectangles = by_id(package.rectangles)};
}

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path = {}) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .path = std::move(path)};
}

KicadPoint arc_point(const DisaSymbolArcRecord& arc, double angle) {
  return {.x = arc.center.x + arc.radius * std::cos(angle), .y = arc.center.y + arc.radius * std::sin(angle)};
}

SymbolGraphicAst arc_graphic(const DisaSymbolArcRecord& arc) {
  SymbolGraphicAst graphic;
  graphic.kind = "arc";
  graphic.start = arc_point(arc, arc.start_angle);
  graphic.mid = arc_point(arc, arc.start_angle + (arc.end_angle - arc.start_angle) / 2.0);
  graphic.end = arc_point(arc, arc.end_angle);
  return graphic;
}

void apply_shape_style(SymbolGraphicAst& graphic, const DisaSymbolShapeRecord& source) {
  if (source.line_width || source.line_style || source.line_visible) {
    StrokeStyle stroke;
    stroke.width = source.line_visible == false ? std::optional<double>(0.0) : source.line_width;
    if (source.line_style) stroke.type = lower_ascii(*source.line_style);
    if (source.line_visible) stroke.visible = *source.line_visible;
    graphic.stroke = std::move(stroke);
  }
  if (source.fill_style) {
    FillStyle fill;
    fill.type = kicad_fill_type(*source.fill_style);
    graphic.fill = std::move(fill);
  }
}

std::optional<SymbolGraphicAst> graphic_from_symbol_shape(const DisaSymbolShapeRecord& source,
                                                          const DisaSymbolMaps& maps,
                                                          std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  auto push_missing = [&](std::string ref) {
    if (diagnostics) {
      diagnostics->push_back(disa_blocking("MISSING_OBJECT_REFERENCE",
                                           "DISA SymbolShape references a missing geometry object: " + ref, path));
    }
  };
  auto push_unsupported = [&](std::string message) {
    if (diagnostics) diagnostics->push_back(disa_blocking("UNSUPPORTED_SYMBOL_SHAPE", std::move(message), path));
  };

  SymbolGraphicAst graphic;
  if (const auto found = maps.rectangles.find(source.shape); found != maps.rectangles.end()) {
    const auto& rectangle = *found->second;
    if (std::abs(rectangle.rotation) > 1e-9) {
      push_unsupported("Rotated DISA Rectangle is not supported by KiCad symbol rectangle export.");
      return std::nullopt;
    }
    graphic.kind = "rectangle";
    graphic.start = KicadPoint{.x = rectangle.position.x, .y = rectangle.position.y - rectangle.height};
    graphic.end = KicadPoint{.x = rectangle.position.x + rectangle.width, .y = rectangle.position.y};
  } else if (const auto found = maps.circles.find(source.shape); found != maps.circles.end()) {
    graphic.kind = "circle";
    graphic.center = found->second->center;
    graphic.radius = found->second->radius;
  } else if (const auto found = maps.line_segments.find(source.shape); found != maps.line_segments.end()) {
    graphic.kind = "polyline";
    graphic.points = {found->second->start, found->second->end};
  } else if (const auto found = maps.arcs.find(source.shape); found != maps.arcs.end()) {
    graphic = arc_graphic(*found->second);
  } else if (const auto found = maps.polycurves.find(source.shape); found != maps.polycurves.end()) {
    std::vector<const DisaSymbolLineSegmentRecord*> lines;
    std::vector<const DisaSymbolArcRecord*> arcs;
    for (const auto& curve_ref : found->second->curves) {
      if (const auto line = maps.line_segments.find(curve_ref); line != maps.line_segments.end()) {
        lines.push_back(line->second);
      } else if (const auto arc = maps.arcs.find(curve_ref); arc != maps.arcs.end()) {
        arcs.push_back(arc->second);
      } else {
        push_missing(curve_ref);
        return std::nullopt;
      }
    }
    if (!lines.empty() && arcs.empty()) {
      graphic.kind = "polyline";
      graphic.points.push_back(lines.front()->start);
      for (const auto* line : lines) {
        if (graphic.points.back().x != line->start.x || graphic.points.back().y != line->start.y) {
          graphic.points.push_back(line->start);
        }
        graphic.points.push_back(line->end);
      }
    } else if (lines.empty() && arcs.size() == 1U) {
      graphic = arc_graphic(*arcs.front());
    } else {
      push_unsupported("DISA Polycurve with mixed or multiple arc segments is not supported.");
      return std::nullopt;
    }
  } else {
    push_missing(source.shape);
    return std::nullopt;
  }
  apply_shape_style(graphic, source);
  return graphic;
}

std::optional<TextEffects> effects_from_text(const DisaSymbolTextRecord* text, const DisaSymbolMaps& maps) {
  if (text == nullptr) return std::nullopt;
  TextEffects effects;
  TextEffects::Font font;
  if (text->font_size) {
    const double size = *text->font_size;
    font.size = KicadPoint{.x = size, .y = size};
  }
  if (const auto found = maps.fonts.find(text->font_definition); found != maps.fonts.end()) {
    if (!found->second->font_family.empty() && !equals_ascii_ci(found->second->font_family, "Arial")) {
      font.face = found->second->font_family;
    }
    if (found->second->italic == true) font.italic = true;
    if (found->second->weight && *found->second->weight > 400.0) font.bold = true;
  }
  if (font.size || font.bold || font.italic || font.face) effects.font = std::move(font);
  return effects.font ? std::optional<TextEffects>(std::move(effects)) : std::nullopt;
}

std::optional<KicadAt> at_from_text(const DisaSymbolTextRecord* text) {
  if (text == nullptr) return std::nullopt;
  return KicadAt{.x = text->origin.x, .y = text->origin.y, .rotation = text->rotation * 180.0 / kPi};
}

std::optional<SymbolGraphicAst> graphic_from_text_record(const DisaSymbolTextRecord* text, const DisaSymbolMaps& maps) {
  if (text == nullptr) return std::nullopt;
  SymbolGraphicAst graphic;
  graphic.kind = "text";
  graphic.value = text->text;
  graphic.at = at_from_text(text);
  graphic.effects = effects_from_text(text, maps);
  return graphic;
}

std::optional<SymbolGraphicAst> graphic_from_symbol_text(const DisaSymbolTextShapeRecord& source,
                                                         const DisaSymbolMaps& maps,
                                                         std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  const auto found = maps.texts.find(source.text);
  if (found == maps.texts.end()) {
    if (diagnostics) {
      diagnostics->push_back(disa_blocking(
          "MISSING_OBJECT_REFERENCE", "DISA SymbolText references a missing Text2D: " + source.text, std::move(path)));
    }
    return std::nullopt;
  }
  return graphic_from_text_record(found->second, maps);
}

PropertyIR property_from_attribute(const std::string& symbol_id, const DisaSymbolAttributeRecord& attribute,
                                   const DisaSymbolMaps& maps) {
  const auto* text = attribute.text.empty() ? nullptr : maps.texts.at(attribute.text);
  PropertyIR property;
  property.id = symbol_id + "/property:" + encode_id_component(attribute.id.empty() ? attribute.key : attribute.id);
  property.key = attribute.key;
  property.value = attribute.value;
  property.at = at_from_text(text);
  if (!attribute.value_visible) property.hidden = true;
  property.effects = effects_from_text(text, maps);
  return property;
}

bool has_property_key(const std::vector<PropertyIR>& properties, std::string_view key) {
  return std::any_of(properties.begin(), properties.end(), [&](const auto& property) { return property.key == key; });
}

TextEffects default_property_effects(double size) {
  TextEffects effects;
  TextEffects::Font font;
  font.size = KicadPoint{.x = size, .y = size};
  effects.font = std::move(font);
  return effects;
}

struct SymbolBounds {
  bool has = false;
  double left = 0.0;
  double right = 0.0;
  double top = 0.0;
  double bottom = 0.0;
};

void include_point(SymbolBounds& bounds, const KicadPoint& point) {
  if (!bounds.has) {
    bounds = {.has = true, .left = point.x, .right = point.x, .top = point.y, .bottom = point.y};
    return;
  }
  bounds.left = std::min(bounds.left, point.x);
  bounds.right = std::max(bounds.right, point.x);
  bounds.top = std::max(bounds.top, point.y);
  bounds.bottom = std::min(bounds.bottom, point.y);
}

void include_at(SymbolBounds& bounds, const std::optional<KicadAt>& at) {
  if (at) include_point(bounds, KicadPoint{.x = at->x, .y = at->y});
}

void include_graphic_bounds(SymbolBounds& bounds, const SymbolGraphicAst& graphic) {
  if (graphic.start) include_point(bounds, *graphic.start);
  if (graphic.end) include_point(bounds, *graphic.end);
  if (graphic.mid) include_point(bounds, *graphic.mid);
  if (graphic.center) {
    const double radius = graphic.radius.value_or(0.0);
    include_point(bounds, KicadPoint{.x = graphic.center->x - radius, .y = graphic.center->y - radius});
    include_point(bounds, KicadPoint{.x = graphic.center->x + radius, .y = graphic.center->y + radius});
  }
  for (const auto& point : graphic.points) include_point(bounds, point);
  include_at(bounds, graphic.at);
}

SymbolBounds symbol_bounds(const SymbolIR& symbol) {
  SymbolBounds bounds;
  for (const auto& unit : symbol.units) {
    for (const auto& graphic : unit.graphics) include_graphic_bounds(bounds, graphic.ast);
  }
  if (bounds.has) return bounds;
  for (const auto& unit : symbol.units) {
    for (const auto& pin : unit.pins) include_at(bounds, pin.at);
  }
  return bounds;
}

PropertyIR default_property(const std::string& symbol_id, std::string key, std::string value,
                            std::optional<KicadAt> at, bool hidden, double font_size) {
  PropertyIR property;
  property.id = symbol_id + "/property:" + encode_id_component(key);
  property.key = std::move(key);
  property.value = std::move(value);
  property.at = std::move(at);
  if (hidden) property.hidden = true;
  property.effects = default_property_effects(font_size);
  property.synthesized = true;
  return property;
}

std::optional<DisaSymbolIrMetadata> metadata_from_disa_symbol(const DisaSymbolRecord& source) {
  DisaSymbolIrMetadata metadata;
  bool has_metadata = false;
  if (source.is_homogeneous) {
    metadata.is_homogeneous = source.is_homogeneous;
    has_metadata = true;
  }
  if (source.purpose) {
    metadata.purpose = source.purpose;
    has_metadata = true;
  }
  if (source.tolerance) {
    metadata.tolerance_is_zero = source.tolerance->is_zero;
    metadata.tolerance_limits_value = source.tolerance->limits_value;
    metadata.tolerance_type = source.tolerance->tolerance_type;
    has_metadata = metadata.tolerance_is_zero || metadata.tolerance_limits_value || metadata.tolerance_type || has_metadata;
  }
  return has_metadata ? std::optional<DisaSymbolIrMetadata>(std::move(metadata)) : std::nullopt;
}

void apply_required_kicad_properties(SymbolIR& symbol) {
  const auto bounds = symbol_bounds(symbol);
  const double center_x = bounds.has ? (bounds.left + bounds.right) / 2.0 : 0.0;
  const double top = bounds.has ? bounds.top : 0.0;
  const double bottom = bounds.has ? bounds.bottom : 0.0;
  const KicadAt reference_at{.x = center_x, .y = top + 1.27, .rotation = 0.0};
  const KicadAt value_at{.x = center_x, .y = bottom - 1.27, .rotation = 0.0};
  const KicadAt hidden_at{.x = 0.0, .y = 0.0, .rotation = 0.0};
  std::vector<PropertyIR> required;
  if (!has_property_key(symbol.properties, "Reference")) {
    required.push_back(default_property(symbol.id, "Reference", "U", reference_at, false, 1.27));
  }
  if (!has_property_key(symbol.properties, "Value")) {
    required.push_back(default_property(symbol.id, "Value", symbol.name, value_at, false, 1.778));
  }
  if (!has_property_key(symbol.properties, "Footprint")) {
    required.push_back(default_property(symbol.id, "Footprint", "", hidden_at, true, 1.524));
  }
  if (!has_property_key(symbol.properties, "Datasheet")) {
    required.push_back(default_property(symbol.id, "Datasheet", "", hidden_at, true, 1.524));
  }
  required.insert(required.end(), symbol.properties.begin(), symbol.properties.end());
  symbol.properties = std::move(required);
}

PinIR pin_from_record(const std::string& unit_id, const DisaPinRecord& source_pin, const DisaSymbolMaps& maps) {
  PinIR pin;
  pin.id = unit_id + "/pin:" + encode_id_component(source_pin.id);
  pin.electrical_type = kicad_electrical_type(source_pin.electrical_type, source_pin.name);
  pin.graphic_style = kicad_pin_graphic_style(source_pin.pin_shape);
  pin.at = source_pin.at;
  pin.length = source_pin.length;
  if (!source_pin.visible) pin.hidden = true;
  pin.name = source_pin.name;
  pin.number = source_pin.number;
  if (const auto attribute = maps.attributes.find(source_pin.name_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.name_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps);
    pin.name_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
  }
  if (const auto attribute = maps.attributes.find(source_pin.number_attribute_id); attribute != maps.attributes.end()) {
    const auto text = maps.texts.find(attribute->second->text);
    pin.number_effects = text == maps.texts.end() ? std::nullopt : effects_from_text(text->second, maps);
    pin.number_at = text == maps.texts.end() ? std::nullopt : at_from_text(text->second);
  }
  return pin;
}

bool is_bare_disa_subpart_name(std::string_view name) {
  return name.empty() || name == "1";
}

bool is_explicit_kicad_unit_name(std::string_view symbol_name, std::string_view subpart_name) {
  const std::string prefix = std::string(symbol_name) + "_";
  return subpart_name.rfind(prefix, 0) == 0;
}

std::string common_unit_name(const SymbolIR& symbol) {
  return symbol.name + "_0_1";
}
std::string pin_unit_name(const SymbolIR& symbol) {
  return symbol.name + "_1_1";
}

SymbolUnitIR make_unit(const SymbolIR& symbol, std::string name) {
  SymbolUnitIR unit;
  unit.name = std::move(name);
  unit.id = symbol.id + "/unit:" + encode_id_component(unit.name);
  return unit;
}

void append_non_pin_shape(SymbolUnitIR& unit, const std::string& shape_ref, const DisaSymbolMaps& maps) {
  if (const auto shape = maps.symbol_shapes.find(shape_ref); shape != maps.symbol_shapes.end()) {
    if (const auto graphic_ast = graphic_from_symbol_shape(*shape->second, maps, nullptr, {})) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .ast = *graphic_ast});
    }
  } else if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
    if (const auto graphic_ast = graphic_from_symbol_text(*text->second, maps, nullptr, {})) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .ast = *graphic_ast});
    }
  } else if (const auto text = maps.texts.find(shape_ref); text != maps.texts.end()) {
    if (const auto graphic_ast = graphic_from_text_record(text->second, maps)) {
      unit.graphics.push_back({.id = unit.id + "/graphic:" + encode_id_component(shape_ref),
                               .kind = graphic_ast->kind,
                               .ast = *graphic_ast});
    }
  }
}

void append_explicit_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps) {
  auto unit = make_unit(symbol, source_subpart.name.empty() ? common_unit_name(symbol) : source_subpart.name);
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      unit.pins.push_back(pin_from_record(unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(unit, shape_ref, maps);
  }
  symbol.units.push_back(std::move(unit));
}

void append_synthesized_subpart(SymbolIR& symbol, const DisaSubPartRecord& source_subpart, const DisaSymbolMaps& maps) {
  auto graphics_unit = make_unit(symbol, common_unit_name(symbol));
  auto pins_unit = make_unit(symbol, pin_unit_name(symbol));
  for (const auto& shape_ref : source_subpart.shapes) {
    if (const auto pin = maps.pins.find(shape_ref); pin != maps.pins.end()) {
      pins_unit.pins.push_back(pin_from_record(pins_unit.id, *pin->second, maps));
      continue;
    }
    append_non_pin_shape(graphics_unit, shape_ref, maps);
  }
  if (!graphics_unit.graphics.empty() || pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(graphics_unit));
  }
  if (!pins_unit.pins.empty()) {
    symbol.units.push_back(std::move(pins_unit));
  }
}

std::string sanitize_base_name(std::string name) {
  if (name.empty()) name = "symbol";
  for (char& ch : name) {
    const auto byte = static_cast<unsigned char>(ch);
    if (!std::isalnum(byte) && ch != '-' && ch != '_' && ch != '.') ch = '_';
  }
  name.erase(std::remove(name.begin(), name.end(), '/'), name.end());
  return name.empty() ? "symbol" : name;
}

SymbolExportDiagnostic blocking(std::string code, std::string message) {
  return {.severity = "blocking", .code = std::move(code), .message = std::move(message), .category = "export"};
}

bool has_blocking_export_diagnostic(const SymbolExportResult& result) {
  return std::any_of(result.diagnostics.begin(), result.diagnostics.end(),
                     [](const auto& diagnostic) { return diagnostic.severity == "blocking"; });
}

std::optional<LosslessSemanticSource> symbol_lossless_source(const SymbolIR& symbol, const SymbolExportOptions& options,
                                                             bool single_symbol) {
  // 单符号导出可以继续携带原始整文件 source；多符号库拆成多个 DSYM 时，每个 DSYM 的显式摘要只包含
  // 一个 symbol，因此 lossless source 也必须收敛到同一个 symbol。否则生成后自校验会拿 1 个 symbol
  // 的 DISA 摘要去比对整库 source，目录回转也会因为重复恢复整库而放大输入体积和符号数量。
  if (!options.lossless_source || single_symbol) return options.lossless_source;

  SymbolLibraryIR library;
  library.symbols.push_back(symbol);
  if (options.lossless_source->format_id == "kicad-symbol-lib") {
    return make_lossless_source("kicad-symbol-lib",
                                serialize_kicad_symbol_library_from_ir(library, options.trailing_newline));
  }
  if (options.lossless_source->format_id == "gsch-symbol-lib") {
    return make_lossless_source("gsch-symbol-lib",
                                serialize_gsch_symbol_library_from_ir(library, options.trailing_newline));
  }
  // 只有 KiCad/GSch 原文能恢复为 SymbolLibraryIR。其他 lossless 来源保留原样写入，交给对应解析器
  // 按格式合同处理，避免在这里把 DISA 自身的跨格式信息误改成 S-expression。
  return options.lossless_source;
}

std::string artifact_filename(const SymbolIR& symbol, const SymbolExportOptions& options, std::string_view suffix,
                              bool single_symbol, std::size_t symbol_index) {
  if (single_symbol && options.filename) return sanitize_base_name(*options.filename) + std::string(suffix);
  if (!single_symbol) {
    // 目录输入层会按文件名做稳定排序；多符号库拆成多个 DSYM 时显式写入序号，才能在跨文件系统、
    // 压缩包或 PC 临时目录中恢复原始符号顺序，而不是退化成字母序。
    std::ostringstream prefix;
    prefix << std::setw(4) << std::setfill('0') << (symbol_index + 1U) << "-";
    return prefix.str() + sanitize_base_name(symbol.name) + std::string(suffix);
  }
  return sanitize_base_name(symbol.name) + std::string(suffix);
}

}  // namespace

bool has_blocking_disa_diagnostic(const DisaSymbolPackage& package) {
  return std::any_of(package.diagnostics.begin(), package.diagnostics.end(),
                     [](const auto& diagnostic) { return diagnostic.severity == "blocking"; });
}

void validate_disa_symbol_package(DisaSymbolPackage& package) {
  const auto maps = maps_for_package(package);
  for (std::size_t index = 0; index < package.attributes.size(); ++index) {
    const auto& attribute = package.attributes[index];
    if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) {
      package.diagnostics.push_back(disa_blocking("MISSING_OBJECT_REFERENCE",
                                                  "DISA SymbolAttribute references a missing Text2D: " + attribute.text,
                                                  "$.SymbolAttribute[" + std::to_string(index) + "].Text"));
    }
  }
  for (std::size_t symbol_index = 0; symbol_index < package.symbols.size(); ++symbol_index) {
    const auto& symbol = package.symbols[symbol_index];
    for (std::size_t subpart_index = 0; subpart_index < symbol.subparts.size(); ++subpart_index) {
      const auto& subpart = symbol.subparts[subpart_index];
      for (std::size_t shape_index = 0; shape_index < subpart.shapes.size(); ++shape_index) {
        const auto& shape_ref = subpart.shapes[shape_index];
        if (maps.pins.find(shape_ref) != maps.pins.end()) continue;
        const auto path = "$.Symbol[" + std::to_string(symbol_index) + "].SubPart[" + std::to_string(subpart_index) +
                          "].Shapes[" + std::to_string(shape_index) + "]";
        if (const auto text = maps.symbol_texts.find(shape_ref); text != maps.symbol_texts.end()) {
          (void)graphic_from_symbol_text(*text->second, maps, &package.diagnostics, path);
          continue;
        }
        if (maps.texts.find(shape_ref) != maps.texts.end()) continue;
        const auto shape = maps.symbol_shapes.find(shape_ref);
        if (shape == maps.symbol_shapes.end()) {
          package.diagnostics.push_back(
              disa_blocking("MISSING_OBJECT_REFERENCE",
                            "DISA SubPart references a missing Pin, SymbolShape or SymbolText: " + shape_ref, path));
          continue;
        }
        (void)graphic_from_symbol_shape(*shape->second, maps, &package.diagnostics, path);
      }
    }
  }
}

SymbolLibraryIR to_symbol_library_ir(const DisaSymbolPackage& package) {
  // 如果 DSYM 携带且通过校验的 KiCad/GSch lossless 源，优先恢复完整 IR；否则只能使用 DISA 原生
  // 子集，避免把缺失的 KiCad 几何或高级属性凭空补出来。
  if (package.lossless_source && !has_blocking_disa_diagnostic(package)) {
    if (const auto restored = ir_from_lossless_source(*package.lossless_source)) {
      return *restored;
    }
  }

  SymbolLibraryIR library;
  library.generator = "disa-symbol-package";
  const auto maps = maps_for_package(package);
  for (const auto& source_symbol : package.symbols) {
    SymbolIR symbol;
    symbol.id = "disa:symbol:" + encode_id_component(source_symbol.id);
    symbol.name = source_symbol.name.empty() ? source_symbol.id : source_symbol.name;
    symbol.pin_names = PinDisplayOptions{.offset = 1.016};
    symbol.disa_metadata = metadata_from_disa_symbol(source_symbol);

    for (const auto& attribute : package.attributes) {
      if (attribute.key == "Pin Name" || attribute.key == "Pin Number") continue;
      if (!attribute.text.empty() && maps.texts.find(attribute.text) == maps.texts.end()) continue;
      symbol.properties.push_back(property_from_attribute(symbol.id, attribute, maps));
    }

    std::vector<DisaSubPartRecord> subparts = source_symbol.subparts;
    if (subparts.empty()) {
      DisaSubPartRecord fallback{.name = "1"};
      for (const auto& shape : package.symbol_shapes) fallback.shapes.push_back(shape.id);
      for (const auto& text : package.symbol_texts) fallback.shapes.push_back(text.id);
      for (const auto& pin : package.pins) fallback.shapes.push_back(pin.id);
      subparts.push_back(std::move(fallback));
    }
    for (const auto& source_subpart : subparts) {
      if (!is_bare_disa_subpart_name(source_subpart.name) &&
          is_explicit_kicad_unit_name(symbol.name, source_subpart.name)) {
        append_explicit_subpart(symbol, source_subpart, maps);
      } else {
        append_synthesized_subpart(symbol, source_subpart, maps);
      }
    }
    apply_required_kicad_properties(symbol);
    library.symbols.push_back(std::move(symbol));
  }
  return library;
}

SymbolExportResult export_disa_symbol_artifacts(const SymbolLibraryIR& ir, const SymbolExportOptions& options,
                                                std::string_view format_id) {
  SymbolExportResult result;
  if (ir.symbols.empty()) {
    result.diagnostics.push_back(
        blocking("EMPTY_SYMBOL_LIBRARY", "Cannot export DISA DSYM from an empty symbol library."));
    result.ok = false;
    return result;
  }

  const bool single_symbol = ir.symbols.size() == 1U;
  for (std::size_t symbol_index = 0; symbol_index < ir.symbols.size(); ++symbol_index) {
    const auto& symbol = ir.symbols[symbol_index];
    // 多符号库导出为多个 DSYM artifact；强行把多个 KiCad symbol 塞进单个外部符号对象会让对象身份、
    // 文件名和回转语义都变得含糊。
    const auto artifact_lossless_source = symbol_lossless_source(symbol, options, single_symbol);
    std::string content;
    std::string filename;
    if (format_id == "disa-json-dsym") {
      filename = artifact_filename(symbol, options, ".json.dsym", single_symbol, symbol_index);
      content =
          serialize_disa_symbol_package_json(symbol, options.space, options.trailing_newline, artifact_lossless_source);
      if (has_blocking_disa_diagnostic(parse_disa_symbol_package_json(content))) {
        result.diagnostics.push_back(blocking("GENERATED_DISA_INVALID", "Generated DISA JSON DSYM did not reparse."));
        continue;
      }
    } else if (format_id == "disa-xml-dsym") {
      filename = artifact_filename(symbol, options, ".xml.dsym", single_symbol, symbol_index);
      content = serialize_disa_symbol_package_xml(symbol, options.trailing_newline, artifact_lossless_source);
      if (has_blocking_disa_diagnostic(parse_disa_symbol_package_xml(content))) {
        result.diagnostics.push_back(blocking("GENERATED_DISA_INVALID", "Generated DISA XML DSYM did not reparse."));
        continue;
      }
    } else {
      result.diagnostics.push_back(
          blocking("UNSUPPORTED_EXPORT", "Unsupported DISA export format: " + std::string(format_id)));
      continue;
    }
    result.artifacts.push_back({std::move(filename), std::string(format_id), "symbol-library", std::move(content)});
  }

  result.ok = !has_blocking_export_diagnostic(result);
  return result;
}

}  // namespace kicad_interop
