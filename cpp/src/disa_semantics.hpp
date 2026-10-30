#pragma once

#include "disa_geometry.hpp"

#include "disa_xml_document.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/sexpr.hpp"

namespace disa_converter::detail {
inline constexpr std::string_view kSemanticNamespace = "http://disa.org.cn/ECAD/STD/2024/XMLSchema/SymbolPackage";
inline constexpr std::size_t kConversionOutputLimit = 256U * 1024U * 1024U;
struct SemanticRoot { std::string id, name; };
struct SemanticDocument {
  DisaXmlDocument xml;
  std::vector<SemanticRoot> roots;
  std::vector<Diagnostic> diagnostics;
  bool footprint = false;
};

SemanticDocument read_semantic_document(std::string_view source, bool footprint, const DisaXmlLimits& limits = {});
inline SExprParseLimits conversion_read_limits(std::size_t bytes) {
  if (bytes > kConversionOutputLimit) throw GeometryResourceLimit("目标输出超过 256 MiB 上限");
  // 合并目录可以超过单个源文件的大小；深度和单字段限制仍使用原有安全边界。
  SExprParseLimits limits{};
  limits.max_input_bytes = bytes;
  limits.max_tokens = bytes;
  return limits;
}
}  // namespace disa_converter::detail
