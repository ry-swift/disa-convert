#include "kicad_interop/footprint.hpp"

#include <sstream>
#include <string_view>

namespace kicad_interop {
namespace {

// Footprint IR JSON 是内部可验证投影，不声明为 DFOO 或 KiCad 的无损 JSON。字段顺序手写固定，便于
// PC 侧日志、回归测试和人工 diff 稳定定位 pad、图形和属性数量变化。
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
  void finish_newline(bool trailing_newline) { if (trailing_newline) out_ << '\n'; }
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
    if (!first_.back()) out_ << ',';
    if (space_ > 0) out_ << '\n' << std::string(depth_ * static_cast<std::size_t>(space_), ' ');
    first_.back() = false;
  }
  void close(char ch) {
    --depth_;
    const bool was_first = first_.back();
    first_.pop_back();
    if (!was_first && space_ > 0) out_ << '\n' << std::string(depth_ * static_cast<std::size_t>(space_), ' ');
    out_ << ch;
  }
  void write_string(std::string_view value) { out_ << '"' << json_escape(value) << '"'; }

  std::ostringstream out_;
  int space_ = 2;
  std::size_t depth_ = 0;
  std::vector<bool> first_;
};

void write_point(JsonWriter& json, const KicadPoint& point) {
  json.number_field("x", point.x);
  json.number_field("y", point.y);
}

void write_at(JsonWriter& json, const KicadAt& at) {
  json.number_field("x", at.x);
  json.number_field("y", at.y);
  json.number_field("rotation", at.rotation);
}

void write_pad(JsonWriter& json, const FootprintPadIR& pad) {
  json.begin_object_element();
  json.string_field("id", pad.id);
  json.string_field("number", pad.number);
  json.string_field("shape", pad.shape);
  json.begin_object_field("at");
  write_at(json, pad.at);
  json.end_object();
  json.begin_object_field("size");
  write_point(json, pad.size);
  json.end_object();
  json.begin_array_field("layers");
  for (const auto& layer : pad.layers) json.string_element(layer);
  json.end_array();
  json.end_object();
}

void write_line(JsonWriter& json, const FootprintLineIR& line) {
  json.begin_object_element();
  json.string_field("id", line.id);
  json.string_field("layer", line.layer);
  json.number_field("width", line.width);
  json.begin_object_field("start");
  write_point(json, line.start);
  json.end_object();
  json.begin_object_field("end");
  write_point(json, line.end);
  json.end_object();
  json.end_object();
}

void write_attribute(JsonWriter& json, const FootprintAttributeIR& attribute) {
  json.begin_object_element();
  json.string_field("id", attribute.id);
  json.string_field("key", attribute.key);
  json.string_field("value", attribute.value);
  json.string_field("layer", attribute.layer);
  json.bool_field("valueVisible", attribute.value_visible);
  json.end_object();
}

void write_property(JsonWriter& json, const FootprintPropertyIR& property) {
  json.begin_object_element();
  json.string_field("key", property.key);
  json.string_field("value", property.value);
  json.end_object();
}

}  // namespace

std::string serialize_footprint_ir_json(const FootprintPackageIR& package, int space, bool trailing_newline) {
  JsonWriter json(space);
  json.begin_object();
  json.begin_array_field("footprints");
  for (const auto& footprint : package.footprints) {
    json.begin_object_element();
    json.string_field("id", footprint.id);
    json.string_field("name", footprint.name);
    json.string_field("reference", footprint.reference);
    json.string_field("value", footprint.value);
    json.begin_array_field("pads");
    for (const auto& pad : footprint.pads) write_pad(json, pad);
    json.end_array();
    json.begin_array_field("lines");
    for (const auto& line : footprint.lines) write_line(json, line);
    json.end_array();
    json.begin_array_field("attributes");
    for (const auto& attribute : footprint.attributes) write_attribute(json, attribute);
    json.end_array();
    json.begin_array_field("properties");
    for (const auto& property : footprint.properties) write_property(json, property);
    json.end_array();
    json.end_object();
  }
  json.end_array();
  json.end_object();
  json.finish_newline(trailing_newline);
  return json.str();
}

}  // namespace kicad_interop
