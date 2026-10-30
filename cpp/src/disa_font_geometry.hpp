#pragma once

#include "disa_xml_document.hpp"
#include "disa_converter/symbol.hpp"
#include "disa_geometry.hpp"
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

namespace disa_converter::detail {
class EmbeddedFontUnsupported : public GeometryUnsupported {
 public:
  using GeometryUnsupported::GeometryUnsupported;
};
struct EmbeddedText {
  std::vector<std::vector<Point2D>> polygons;
};
class DisaEmbeddedFonts {
 public:
  explicit DisaEmbeddedFonts(const DisaXmlDocument& doc);
  bool matches(std::size_t text) const;
  bool covers_font(std::size_t font, const std::unordered_set<std::string>& active_texts) const;
  std::vector<std::pair<std::string, std::string>> definition(std::size_t text) const;
  EmbeddedText project(std::size_t text, std::size_t max_segments, std::size_t& work) const;
 private:
  const DisaXmlDocument& doc_;
  std::unordered_map<std::string, std::size_t> ids_;
  std::map<std::pair<std::string, std::string>, std::vector<std::size_t>> subsets_;
  std::unordered_map<std::string, std::vector<std::size_t>> texts_by_font_;
  const std::vector<std::size_t>* find(std::size_t text) const;
};
}
