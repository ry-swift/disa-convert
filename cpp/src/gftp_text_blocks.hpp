#pragma once

#include "disa_converter/footprint.hpp"
#include "disa_converter/sexpr.hpp"

#include <array>
#include <map>
#include <vector>

namespace disa_converter::detail {
class GftpTextBlocks {
public:
  void append_effects(std::vector<SExprNode>& text_items, const FootprintTextIR& text);
  void append_settings(std::vector<SExprNode>& root) const;

private:
  // 高、宽、线粗、字距、行距均按最终六位毫米值去重。
  using Dimensions = std::array<double, 5>;
  std::map<Dimensions, std::size_t> indices_;
  std::vector<Dimensions> blocks_;
};
}  // namespace disa_converter::detail
