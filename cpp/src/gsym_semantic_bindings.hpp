#pragma once

#include "disa_semantic_properties.hpp"
#include "disa_geometry.hpp"

namespace disa_converter::detail {

// 在复制长源ID前计费，避免一个被大量复用的字形放大绑定记录。
class GsymSemanticBindings {
 public:
  explicit GsymSemanticBindings(std::size_t& remaining) : remaining_(remaining) {}

  void add(std::string_view type, std::string_view id, const std::string& path) {
    if (id.empty()) return;
    for (const auto size : {type.size(), id.size(), path.size(), std::size_t{128}}) {
      if (size > remaining_) throw GeometryResourceLimit("GSYM源归属绑定超过128MiB预算");
      remaining_ -= size;
    }
    values.push_back({std::string(type), std::string(id), path});
  }

  void span(std::string_view type, std::string_view id, const std::string& parent,
            std::size_t begin, std::size_t end) {
    for (auto index = begin; index < end; ++index)
      add(type, id, parent + "/" + std::to_string(index));
  }

  std::vector<SemanticBinding> values;

 private:
  std::size_t& remaining_;
};

}  // namespace disa_converter::detail
