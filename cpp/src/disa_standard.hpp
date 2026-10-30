#pragma once

#include "disa_xml_document.hpp"
#include "disa_converter/array_view.hpp"

namespace disa_converter::detail {
struct SchemaField {
  std::string_view owner, name, type;
  unsigned maximum;  // 0 表示无界；必选项由正文与兼容合同决定。
};
struct SchemaEnum { std::string_view name, values; };
struct SchemaRoot { int part; std::string_view name; };
ArrayView<SchemaField> standard_fields();
ArrayView<SchemaRoot> standard_roots();
ArrayView<SchemaEnum> standard_enums();
std::string_view standard_field_policy(std::string_view owner, std::string_view field);
bool is_empty_rectangle_chamfer(std::string_view owner, std::string_view field, std::string_view value);
std::string_view legacy_rectangle_chamfer_type(std::string_view owner, std::string_view field,
                                             std::string_view value);
bool standard_object_supported(std::string_view type, bool footprint);
std::vector<DisaXmlDiagnostic> validate_standard_object(const DisaXmlDocument& document,
                                                      std::size_t node, bool footprint,
                                                      bool empty_paste_rectangle = false,
                                                      bool embedded_font = false);
// 按 URI 归一化前缀，不接受同名但属于其它命名空间的元素。
void normalize_disa_namespace(DisaXmlDocument& document);
void normalize_disa_identifiers(DisaXmlDocument& document);
std::vector<double> disa_color(const DisaXmlDocument& document, std::size_t node, std::string_view field);
std::vector<DisaXmlDiagnostic> validate_standard_cycles(const DisaXmlDocument& document, std::string_view root_type);
}  // namespace disa_converter::detail
