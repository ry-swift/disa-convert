#pragma once

#include "disa_xml_document.hpp"

namespace disa_converter::detail {
// 正文中无法由字段目录表达的约束；不把目标端能力当成源格式错误。
std::vector<DisaXmlDiagnostic> validate_source_constraints(
    const DisaXmlDocument& document, std::size_t node, std::string_view owner,
    std::span<const std::string> names = {});
}
