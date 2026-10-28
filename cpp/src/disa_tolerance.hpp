#pragma once

#include "disa_converter/symbol.hpp"
#include "disa_xml_document.hpp"

namespace disa_converter::detail {
// node 为声明 Tolerance 的所属对象；names 可使用标准校验层解析后的命名空间名称。
std::vector<DisaXmlDiagnostic> validate_disa_tolerances(
    const DisaXmlDocument& document, std::size_t node, std::span<const std::string> names = {});
// 业务层在命名空间归一化及源校验后读取；声明顺序和同类型多条容差均须保留。
std::vector<GeometryTolerance> read_disa_tolerances(const DisaXmlDocument& document, std::size_t node);
}  // namespace disa_converter::detail
