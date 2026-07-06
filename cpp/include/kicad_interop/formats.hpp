#pragma once

#include <optional>
#include <span>
#include <string_view>

namespace kicad_interop {

// FormatRegistry 是 C++ CLI 的格式能力事实源。领域 parser/exporter 仍可以保留协议内部常量，
// 但 CLI 参数校验、root-token 识别、scaffold artifact 和未来新增格式入口都应先经过这里，避免
// 新格式在 main.cpp、parser 和测试之间形成互相漂移的字符串分支。
enum class DocumentKind {
  SymbolLibrary,
  Schematic,
  Footprint,
};

enum class FormatId {
  KicadSymbolLib,
  GschSymbolLib,
  KicadSchematic,
  KicadFootprint,
  GftpFootprint,
  SymbolIrJson,
  SchematicIrJson,
  FootprintIrJson,
  DisaJsonDsym,
  DisaXmlDsym,
  DisaJsonDfoo,
  DisaXmlDfoo,
};

struct FormatInfo {
  FormatId id;
  DocumentKind kind;
  std::string_view format_id;
  std::string_view root_token;
  std::string_view default_extension;
  bool can_read = false;
  bool can_write = false;
  bool supports_directory_input = false;
  bool supports_compare_source = false;
  bool supports_scaffold_artifact = false;
  bool internal_only = false;
};

std::span<const FormatInfo> all_format_infos();
std::string_view document_kind_to_string(DocumentKind kind);
std::optional<DocumentKind> document_kind_from_string(std::string_view value);
std::string_view format_id_to_string(FormatId id);
const FormatInfo* find_format(std::string_view format_id);
const FormatInfo* find_format(FormatId id);
const FormatInfo* find_format_by_root_token(std::string_view root_token);
std::optional<std::string_view> auto_output_format_for_input(std::string_view input_format_id);
bool is_supported_input_format(std::string_view format_id);
std::string_view default_extension_for_format(std::string_view format_id);
bool supports_scaffold_artifact(DocumentKind kind, std::string_view format_id);

}  // namespace kicad_interop
