#pragma once

#include <array>
#include <optional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace disa_converter {

struct GeometryTolerance {
  std::string type;
  bool is_zero = false;
  double limit = 0;
};

struct SemanticDrillFigure {
  std::string type;
  std::string characters;
  std::optional<double> width;
  std::optional<double> height;
};

struct SemanticDrillMetadata {
  std::optional<double> tolerance_x;
  std::optional<double> tolerance_y;
  std::optional<SemanticDrillFigure> figure;
};

struct SemanticRegionRules {
  std::string type;
  std::string layer;
  std::vector<std::string> prohibited_options;
};

struct SemanticAttachmentMetadata {
  std::string source;
  std::string board;
  bool mirror = false;
  bool keep_ratio = false;
  double x = 0, y = 0, width = 0, height = 0, rotation = 0;
  double chamfer_x = 0, chamfer_y = 0;
  std::array<std::string, 4> corners;
};

struct SemanticSubPart {
  std::string name;
  std::optional<std::string> mode;
  std::vector<std::string> shapes;
};

struct SemanticSymbolStructure {
  std::optional<bool> homogeneous;
  std::vector<SemanticSubPart> subparts;
};

struct SemanticObject {
  std::string source_type;
  std::string source_id;
  std::optional<double> depth;
  std::optional<double> fill_line_width;
  std::optional<std::string> fill_style;
  std::optional<std::string> pin_color;
  bool ground_pin = false;
  std::optional<std::string> footprint_attribute_color;
  std::vector<GeometryTolerance> tolerances;
  std::optional<std::string> attribute_key;
  std::optional<std::string> attribute_value;
  std::optional<bool> key_visible;
  std::optional<bool> value_visible;
  std::optional<std::string> pad_stack_type;
  std::optional<SemanticDrillMetadata> drill;
  std::optional<SemanticRegionRules> region;
  std::optional<std::string> image_layer;
  std::optional<bool> image_mirrored;
  std::optional<bool> image_keep_ratio;
  std::optional<std::string> purpose;
  std::optional<SemanticAttachmentMetadata> attachment;
  std::optional<SemanticSymbolStructure> symbol_structure;
  std::vector<std::string> pin_attributes;
  std::vector<std::pair<std::string, std::string>> text_definition;
  std::vector<std::pair<std::string, std::string>> text_layout;
};

struct SemanticProperties {
  std::string root_type;
  std::string root_id;
  std::string prefix = "DISA.Semantics";
  std::vector<SemanticObject> objects;
};

struct Point2D {
  double x = 0.0;
  double y = 0.0;
};
using TextGlyphs = std::shared_ptr<const std::vector<std::vector<Point2D>>>;

struct Placement2D {
  double x = 0.0;
  double y = 0.0;
  double rotation = 0.0;
};

struct TextEffects {
  struct Font {
    std::optional<Point2D> size;
    std::optional<bool> bold;
    std::optional<bool> italic;
    std::optional<std::string> face;
    std::optional<double> thickness;
    std::vector<double> color;
    // 仅封装数字字体兼容路径使用；原始比例已按实际字号转换为毫米。
    std::optional<double> char_space_mm;
    std::optional<double> line_space_mm;
  };

  std::optional<Font> font;
  std::vector<std::string> justify;
  std::optional<bool> hidden;
  // 内嵌字形已完成字号及世界坐标变换；原生文字仅保留可检索内容，不再参与绘制。
  TextGlyphs glyphs;
};

struct StrokeStyle {
  std::optional<double> width;
  std::optional<std::string> type;
  std::optional<bool> visible;
  std::vector<double> color;
};

struct FillStyle {
  std::optional<std::string> type;
  std::vector<double> color;
  // 样式填充已裁剪为互不重叠的面；基础图元只绘制原轮廓。
  TextGlyphs polygons;
};

struct PinDisplayOptions {
  std::optional<bool> hidden;
  std::optional<double> offset;
};

struct SymbolGraphic {
  std::string kind;
  std::optional<Point2D> start;
  std::optional<Point2D> end;
  std::optional<Point2D> center;
  std::optional<Point2D> mid;
  std::optional<double> radius;
  std::vector<Point2D> points;
  std::optional<std::string> value;
  std::optional<Placement2D> at;
  std::optional<StrokeStyle> stroke;
  std::optional<FillStyle> fill;
  std::optional<TextEffects> effects;
};

struct PropertyIR {
  std::string id;
  std::string key;
  std::string value;
  std::optional<Placement2D> at;
  std::optional<bool> hidden;
  std::optional<TextEffects> effects;
  bool synthesized = false;
  std::string source_id;
};

struct GraphicItemIR {
  std::string id;
  std::string kind;
  SymbolGraphic graphic;
  std::string source_id;
  std::string source_type;
};

struct PinIR {
  std::string id;
  std::string electrical_type;
  std::string graphic_style;
  std::optional<Placement2D> at;
  std::optional<double> length;
  std::optional<bool> hidden;
  std::optional<std::string> name;
  std::optional<std::string> number;
  std::optional<TextEffects> name_effects;
  std::optional<TextEffects> number_effects;
  std::optional<Placement2D> name_at;
  std::optional<Placement2D> number_at;
  std::string source_id;
  std::string name_source_id;
  std::string number_source_id;
  std::vector<PropertyIR> attributes;
};

struct SymbolUnitIR {
  std::string id;
  std::string name;
  std::vector<GraphicItemIR> graphics;
  std::vector<PinIR> pins;
  std::string source_name;
  std::vector<PropertyIR> properties;
  std::optional<std::size_t> source_subpart;
};

struct SymbolIR {
  std::string id;
  std::string name;
  std::vector<PropertyIR> properties;
  std::vector<SymbolUnitIR> units;
  std::optional<PinDisplayOptions> pin_names;
  std::optional<PinDisplayOptions> pin_numbers;
  SemanticProperties semantics;
  std::string purpose;
};

struct SymbolLibraryIR {
  std::vector<SymbolIR> symbols;
};

std::string serialize_gsym(const SymbolLibraryIR& library, bool trailing_newline = true);

}  // namespace disa_converter
