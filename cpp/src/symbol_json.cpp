#include "kicad_interop/symbol.hpp"

#include <sstream>
#include <string_view>

namespace kicad_interop {
namespace {

// Symbol IR JSON 是 PC stdout/document 的稳定业务投影，不是 KiCad 文件的无损 JSON 表示。手写 writer
// 只输出存在的字段，避免 null 噪音和字段顺序漂移改变调用方已经建立的合同。
std::string json_escape(std::string_view value) {
  std::ostringstream out;
  for (const char ch : value) {
    const auto byte = static_cast<unsigned char>(ch);
    switch (ch) {
      case '\\': out << "\\\\"; break;
      case '"': out << "\\\""; break;
      case '\n': out << "\\n"; break;
      case '\r': out << "\\r"; break;
      case '\t': out << "\\t"; break;
      default:
        if (byte < 0x20) {
          constexpr char hex[] = "0123456789abcdef";
          out << "\\u00" << hex[(byte >> 4) & 0x0f] << hex[byte & 0x0f];
        } else {
          out << ch;
        }
        break;
    }
  }
  return out.str();
}

class JsonWriter {
 public:
  explicit JsonWriter(int space) : space_(space < 0 ? 0 : space) {}

  void begin_object() { out_ << '{'; first_.push_back(true); ++depth_; }
  void end_object() { close('}'); }
  void begin_array_field(std::string_view key) { field(key); out_ << '['; first_.push_back(true); ++depth_; }
  void end_array() { close(']'); }
  void begin_object_field(std::string_view key) { field(key); begin_object(); }
  void begin_object_element() { element(); begin_object(); }
  void string_field(std::string_view key, std::string_view value) { field(key); write_string(value); }
  void number_field(std::string_view key, double value) { field(key); out_ << format_s_expr_decimal(value); }
  void bool_field(std::string_view key, bool value) { field(key); out_ << (value ? "true" : "false"); }
  void string_element(std::string_view value) { element(); write_string(value); }
  void number_element(double value) { element(); out_ << format_s_expr_decimal(value); }
  void finish_newline(bool trailing_newline) {
    if (trailing_newline) {
      out_ << '\n';
    }
  }
  [[nodiscard]] std::string str() const { return out_.str(); }

 private:
  void field(std::string_view key) {
    element();
    write_string(key);
    out_ << ':';
    if (space_ > 0) out_ << ' ';
  }
  void element() {
    if (first_.empty()) return;
    if (!first_.back()) {
      out_ << ',';
    }
    if (space_ > 0) {
      out_ << '\n' << std::string(depth_ * static_cast<std::size_t>(space_), ' ');
    }
    first_.back() = false;
  }
  void close(char ch) {
    --depth_;
    const bool was_first = first_.back();
    first_.pop_back();
    if (!was_first && space_ > 0) {
      out_ << '\n' << std::string(depth_ * static_cast<std::size_t>(space_), ' ');
    }
    out_ << ch;
  }
  void write_string(std::string_view value) { out_ << '"' << json_escape(value) << '"'; }

  std::ostringstream out_;
  int space_ = 2;
  std::size_t depth_ = 0;
  std::vector<bool> first_;
};

bool has_font(const TextEffects::Font& font) {
  return font.size || font.bold || font.italic || font.face;
}

bool has_effects(const TextEffects& effects) {
  return (effects.font && has_font(*effects.font)) || !effects.justify.empty() || effects.hidden.has_value();
}

bool has_stroke(const StrokeStyle& stroke) {
  return stroke.width || stroke.type || !stroke.color.empty();
}

bool has_fill(const FillStyle& fill) {
  return fill.type || !fill.color.empty();
}

bool has_pin_display_options(const PinDisplayOptions& options) {
  return options.hidden || options.offset;
}

void write_point_object(JsonWriter& json, const KicadPoint& point) {
  json.number_field("x", point.x);
  json.number_field("y", point.y);
}

void write_point_field(JsonWriter& json, std::string_view key, const std::optional<KicadPoint>& point) {
  if (!point) return;
  json.begin_object_field(key);
  write_point_object(json, *point);
  json.end_object();
}

void write_at_field(JsonWriter& json, std::string_view key, const std::optional<KicadAt>& at) {
  if (!at) return;
  json.begin_object_field(key);
  json.number_field("x", at->x);
  json.number_field("y", at->y);
  json.number_field("rotation", at->rotation);
  json.end_object();
}

void write_color_field(JsonWriter& json, const std::vector<double>& color) {
  if (color.empty()) return;
  json.begin_array_field("color");
  for (const double value : color) {
    json.number_element(value);
  }
  json.end_array();
}

void write_font_field(JsonWriter& json, const std::optional<TextEffects::Font>& font) {
  if (!font || !has_font(*font)) return;
  json.begin_object_field("font");
  write_point_field(json, "size", font->size);
  if (font->bold) json.bool_field("bold", *font->bold);
  if (font->italic) json.bool_field("italic", *font->italic);
  if (font->face) json.string_field("face", *font->face);
  json.end_object();
}

void write_effects_field(JsonWriter& json, std::string_view key, const std::optional<TextEffects>& effects) {
  if (!effects || !has_effects(*effects)) return;
  json.begin_object_field(key);
  write_font_field(json, effects->font);
  if (!effects->justify.empty()) {
    json.begin_array_field("justify");
    for (const auto& item : effects->justify) {
      json.string_element(item);
    }
    json.end_array();
  }
  if (effects->hidden) json.bool_field("hidden", *effects->hidden);
  json.end_object();
}

void write_stroke_field(JsonWriter& json, const std::optional<StrokeStyle>& stroke) {
  if (!stroke || !has_stroke(*stroke)) return;
  json.begin_object_field("stroke");
  if (stroke->width) json.number_field("width", *stroke->width);
  if (stroke->type) json.string_field("type", *stroke->type);
  write_color_field(json, stroke->color);
  json.end_object();
}

void write_fill_field(JsonWriter& json, const std::optional<FillStyle>& fill) {
  if (!fill || !has_fill(*fill)) return;
  json.begin_object_field("fill");
  if (fill->type) json.string_field("type", *fill->type);
  write_color_field(json, fill->color);
  json.end_object();
}

void write_pin_display_field(JsonWriter& json, std::string_view key, const std::optional<PinDisplayOptions>& options) {
  if (!options || !has_pin_display_options(*options)) return;
  json.begin_object_field(key);
  if (options->hidden) json.bool_field("hidden", *options->hidden);
  if (options->offset) json.number_field("offset", *options->offset);
  json.end_object();
}

void write_property(JsonWriter& json, const PropertyIR& property) {
  json.begin_object_element();
  json.string_field("id", property.id);
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  write_at_field(json, "at", property.at);
  if (property.hidden) json.bool_field("hidden", *property.hidden);
  write_effects_field(json, "effects", property.effects);
  json.end_object();
}

void write_graphic(JsonWriter& json, const GraphicItemIR& graphic) {
  json.begin_object_element();
  json.string_field("id", graphic.id);
  json.string_field("kind", graphic.kind);
  write_stroke_field(json, graphic.ast.stroke);
  write_fill_field(json, graphic.ast.fill);
  write_effects_field(json, "effects", graphic.ast.effects);
  write_point_field(json, "start", graphic.ast.start);
  write_point_field(json, "end", graphic.ast.end);
  write_point_field(json, "center", graphic.ast.center);
  write_point_field(json, "mid", graphic.ast.mid);
  if (graphic.ast.radius) json.number_field("radius", *graphic.ast.radius);
  if (!graphic.ast.points.empty()) {
    json.begin_array_field("points");
    for (const auto& point : graphic.ast.points) {
      json.begin_object_element();
      write_point_object(json, point);
      json.end_object();
    }
    json.end_array();
  }
  if (graphic.ast.value) json.string_field("value", *graphic.ast.value);
  write_at_field(json, "at", graphic.ast.at);
  json.end_object();
}

void write_pin(JsonWriter& json, const PinIR& pin) {
  json.begin_object_element();
  json.string_field("id", pin.id);
  json.string_field("electricalType", pin.electrical_type);
  json.string_field("graphicStyle", pin.graphic_style);
  write_at_field(json, "at", pin.at);
  if (pin.length) json.number_field("length", *pin.length);
  if (pin.hidden) json.bool_field("hidden", *pin.hidden);
  if (pin.name) json.string_field("name", *pin.name);
  if (pin.number) json.string_field("number", *pin.number);
  write_effects_field(json, "nameEffects", pin.name_effects);
  write_effects_field(json, "numberEffects", pin.number_effects);
  json.end_object();
}

void write_unit(JsonWriter& json, const SymbolUnitIR& unit) {
  json.begin_object_element();
  json.string_field("id", unit.id);
  json.string_field("name", unit.name);
  json.begin_array_field("graphics");
  for (const auto& graphic : unit.graphics) write_graphic(json, graphic);
  json.end_array();
  json.begin_array_field("pins");
  for (const auto& pin : unit.pins) write_pin(json, pin);
  json.end_array();
  json.end_object();
}

void write_symbol(JsonWriter& json, const SymbolIR& symbol) {
  json.begin_object_element();
  json.string_field("id", symbol.id);
  json.string_field("name", symbol.name);
  if (symbol.extends_name) json.string_field("extends", *symbol.extends_name);
  json.begin_array_field("properties");
  for (const auto& property : symbol.properties) write_property(json, property);
  json.end_array();
  json.begin_array_field("units");
  for (const auto& unit : symbol.units) write_unit(json, unit);
  json.end_array();
  write_pin_display_field(json, "pinNames", symbol.pin_names);
  write_pin_display_field(json, "pinNumbers", symbol.pin_numbers);
  json.end_object();
}

}  // namespace

std::string serialize_symbol_library_json(const SymbolLibraryIR& library, int space, bool trailing_newline) {
  JsonWriter json(space);
  json.begin_object();
  if (library.version) json.number_field("version", *library.version);
  if (library.generator) json.string_field("generator", *library.generator);
  if (library.generator_version) json.string_field("generatorVersion", *library.generator_version);
  json.begin_array_field("symbols");
  for (const auto& symbol : library.symbols) {
    write_symbol(json, symbol);
  }
  json.end_array();
  json.end_object();
  json.finish_newline(trailing_newline);
  return json.str();
}

}  // namespace kicad_interop
