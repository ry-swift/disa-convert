#pragma once

#include "kicad_interop/symbol.hpp"

#include <cstddef>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace kicad_interop::detail {

// IR JSON 是稳定合同而不是通用 JSON DOM。writer 只负责顺序写出调用方明确要求的字段，
// 避免引入 map/object 序列化导致字段顺序漂移，影响 PC 侧日志和 golden diff。
inline std::string json_escape(std::string_view value) {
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

  void begin_object() {
    out_ << '{';
    first_.push_back(true);
    ++depth_;
  }

  void end_object() { close('}'); }

  void begin_array_field(std::string_view key) {
    field(key);
    out_ << '[';
    first_.push_back(true);
    ++depth_;
  }

  void end_array() { close(']'); }

  void begin_object_field(std::string_view key) {
    field(key);
    begin_object();
  }

  void begin_object_element() {
    element();
    begin_object();
  }

  void string_field(std::string_view key, std::string_view value) {
    field(key);
    write_string(value);
  }

  void number_field(std::string_view key, double value) {
    field(key);
    out_ << format_s_expr_decimal(value);
  }

  void bool_field(std::string_view key, bool value) {
    field(key);
    out_ << (value ? "true" : "false");
  }

  void string_element(std::string_view value) {
    element();
    write_string(value);
  }

  void number_element(double value) {
    element();
    out_ << format_s_expr_decimal(value);
  }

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
    if (space_ > 0) {
      out_ << ' ';
    }
  }

  void element() {
    if (first_.empty()) {
      return;
    }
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

inline bool has_font(const TextEffects::Font& font) {
  return font.size || font.bold || font.italic || font.face;
}

inline bool has_effects(const TextEffects& effects) {
  return (effects.font && has_font(*effects.font)) || !effects.justify.empty() || effects.hidden.has_value();
}

inline bool has_stroke(const StrokeStyle& stroke) {
  return stroke.width || stroke.type || stroke.visible || !stroke.color.empty();
}

inline bool has_fill(const FillStyle& fill) {
  return fill.type || !fill.color.empty();
}

inline void write_point_object(JsonWriter& json, const KicadPoint& point) {
  json.number_field("x", point.x);
  json.number_field("y", point.y);
}

inline void write_at_object(JsonWriter& json, const KicadAt& at) {
  json.number_field("x", at.x);
  json.number_field("y", at.y);
  json.number_field("rotation", at.rotation);
}

inline void write_point_field(JsonWriter& json, std::string_view key, const std::optional<KicadPoint>& point) {
  if (!point) {
    return;
  }
  json.begin_object_field(key);
  write_point_object(json, *point);
  json.end_object();
}

inline void write_at_field(JsonWriter& json, std::string_view key, const std::optional<KicadAt>& at) {
  if (!at) {
    return;
  }
  json.begin_object_field(key);
  write_at_object(json, *at);
  json.end_object();
}

inline void write_color_field(JsonWriter& json, std::string_view key, const std::vector<double>& color) {
  if (color.empty()) {
    return;
  }
  json.begin_array_field(key);
  for (const double value : color) {
    json.number_element(value);
  }
  json.end_array();
}

inline void write_color_field(JsonWriter& json, const std::vector<double>& color) {
  write_color_field(json, "color", color);
}

inline void write_font_field(JsonWriter& json, const std::optional<TextEffects::Font>& font) {
  if (!font || !has_font(*font)) {
    return;
  }
  json.begin_object_field("font");
  write_point_field(json, "size", font->size);
  if (font->bold) {
    json.bool_field("bold", *font->bold);
  }
  if (font->italic) {
    json.bool_field("italic", *font->italic);
  }
  if (font->face) {
    json.string_field("face", *font->face);
  }
  json.end_object();
}

inline void write_effects_field(JsonWriter& json, std::string_view key, const std::optional<TextEffects>& effects) {
  if (!effects || !has_effects(*effects)) {
    return;
  }
  json.begin_object_field(key);
  write_font_field(json, effects->font);
  if (!effects->justify.empty()) {
    json.begin_array_field("justify");
    for (const auto& item : effects->justify) {
      json.string_element(item);
    }
    json.end_array();
  }
  if (effects->hidden) {
    json.bool_field("hidden", *effects->hidden);
  }
  json.end_object();
}

inline void write_stroke_field(JsonWriter& json, const std::optional<StrokeStyle>& stroke) {
  if (!stroke || !has_stroke(*stroke)) {
    return;
  }
  json.begin_object_field("stroke");
  if (stroke->width) {
    json.number_field("width", *stroke->width);
  }
  if (stroke->type) {
    json.string_field("type", *stroke->type);
  }
  if (stroke->visible) {
    json.bool_field("visible", *stroke->visible);
  }
  write_color_field(json, stroke->color);
  json.end_object();
}

inline void write_fill_field(JsonWriter& json, const std::optional<FillStyle>& fill) {
  if (!fill || !has_fill(*fill)) {
    return;
  }
  json.begin_object_field("fill");
  if (fill->type) {
    json.string_field("type", *fill->type);
  }
  write_color_field(json, fill->color);
  json.end_object();
}

}  // namespace kicad_interop::detail
