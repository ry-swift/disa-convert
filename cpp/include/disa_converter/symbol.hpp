#pragma once

#include <optional>
#include <string>
#include <vector>

namespace disa_converter {

struct Point2D {
  double x = 0.0;
  double y = 0.0;
};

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
  };

  std::optional<Font> font;
  std::vector<std::string> justify;
  std::optional<bool> hidden;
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
};

struct GraphicItemIR {
  std::string id;
  std::string kind;
  SymbolGraphic graphic;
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
};

struct SymbolUnitIR {
  std::string id;
  std::string name;
  std::vector<GraphicItemIR> graphics;
  std::vector<PinIR> pins;
  std::string source_name;
  std::vector<PropertyIR> properties;
};

struct SymbolIR {
  std::string id;
  std::string name;
  std::vector<PropertyIR> properties;
  std::vector<SymbolUnitIR> units;
  std::optional<PinDisplayOptions> pin_names;
  std::optional<PinDisplayOptions> pin_numbers;
};

struct SymbolLibraryIR {
  std::vector<SymbolIR> symbols;
};

std::string serialize_gsym(const SymbolLibraryIR& library, bool trailing_newline = true);

}  // namespace disa_converter
