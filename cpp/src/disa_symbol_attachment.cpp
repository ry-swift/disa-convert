#include "disa_converter/string_utils.hpp"
#include "disa_symbol_attachment.hpp"
#include "disa_symbol_common.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace disa_converter::detail {
namespace {
struct BlobIssue {
  std::string code;
  std::string message;
  std::string severity = "blocking";
};

bool xml_space(char value) {
  return value == ' ' || value == '\t' || value == '\r' || value == '\n';
}

std::string_view trim(std::string_view value) {
  while (!value.empty() && xml_space(value.front())) value.remove_prefix(1);
  while (!value.empty() && xml_space(value.back())) value.remove_suffix(1);
  return value;
}

bool mime_token(std::string_view value) {
  return !value.empty() && std::all_of(value.begin(), value.end(), [](unsigned char ch) {
    return ch > 32 && ch < 127 && std::string_view("()<>@,;:\\\"/[]?=").find(ch) == std::string_view::npos;
  });
}

bool media_type(std::string_view value) {
  auto separator = value.find(';');
  const auto type = value.substr(0, separator);
  const auto slash = type.find('/');
  if (slash == type.npos || !mime_token(type.substr(0, slash)) || !mime_token(type.substr(slash + 1)))
    return false;
  while (separator != value.npos) {
    value.remove_prefix(separator + 1);
    separator = value.find(';');
    const auto parameter = value.substr(0, separator);
    const auto equals = parameter.find('=');
    if (equals == parameter.npos || !mime_token(parameter.substr(0, equals)) ||
        !mime_token(parameter.substr(equals + 1))) return false;
  }
  return true;
}

int base64_value(unsigned char ch) {
  if (ch >= 'A' && ch <= 'Z') return ch - 'A';
  if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
  if (ch >= '0' && ch <= '9') return ch - '0' + 52;
  if (ch == '+') return 62;
  if (ch == '/') return 63;
  return ch == '=' ? 64 : -1;
}

bool base64_payload(std::string_view value) {
  std::array<int, 4> quartet{};
  std::size_t size = 0;
  bool complete = false;
  // 只验证四字符组与尾部有效位，不分配或解释附件二进制内容。
  for (const auto ch : value) {
    if (xml_space(ch)) continue;
    const auto digit = base64_value(static_cast<unsigned char>(ch));
    if (complete || digit < 0) return false;
    quartet[size++] = digit;
    if (size != quartet.size()) continue;
    if (quartet[0] == 64 || quartet[1] == 64) return false;
    if (quartet[2] == 64) {
      if (quartet[3] != 64 || (quartet[1] & 15) != 0) return false;
      complete = true;
    } else if (quartet[3] == 64) {
      if ((quartet[2] & 3) != 0) return false;
      complete = true;
    }
    size = 0;
  }
  return size == 0;
}

std::optional<BlobIssue> blob_issue(std::string_view source) {
  if (source.size() > 1024U * 1024U)
    return BlobIssue{"RESOURCE_LIMIT_EXCEEDED", "附件Source超过目标单atom的1MiB预算"};
  if (starts_with(source, "blob:")) {
    if (trim(source.substr(5)).empty())
      return BlobIssue{"INVALID_DISA_BLOB", "附件blob引用不能为空"};
    return BlobIssue{"ATTACHMENT_SOURCE_UNRESOLVED",
        "附件Source仅有blob引用，实际附件内容无法恢复；仅输出Board占位边框，未渲染附件内容", "warning"};
  }
  const auto comma = source.find(',');
  if (!starts_with(source, "data:") || comma == source.npos)
    return BlobIssue{"INVALID_DISA_BLOB", "附件Source必须是非空blob引用或内嵌data:<MIME>;base64,<数据>"};
  auto header = source.substr(5, comma - 5);
  constexpr std::string_view encoding = ";base64";
  if (!ends_with(header, encoding))
    return BlobIssue{"INVALID_DISA_BLOB", "附件BLOB正文要求base64编码"};
  header.remove_suffix(encoding.size());
  if (!media_type(header))
    return BlobIssue{"INVALID_DISA_BLOB", "附件BLOB的MIME类型或参数非法"};
  if (!base64_payload(source.substr(comma + 1)))
    return BlobIssue{"INVALID_DISA_BLOB", "附件Base64字符、分组或尾部填充非法"};
  return std::nullopt;
}
}  // namespace

std::vector<DisaXmlDiagnostic> validate_symbol_attachment(
    const DisaXmlDocument& document, std::size_t node, ArrayView<std::string> names) {
  std::vector<DisaXmlDiagnostic> diagnostics;
  for (const auto field : {"Board", "KeepRatio", "Mirror", "Source"}) {
    const auto fields = disa_xml_children(document, node, field, names);
    if (fields.size() != 1) {
      diagnostics.push_back({"blocking", "INVALID_DISA_CARDINALITY",
          std::string("SymbolAttachment.") + field + "必须声明且只出现一次", document.nodes[node].path});
      continue;
    }
    const auto at = fields.front();
    const bool nested = std::any_of(document.nodes[at].children.begin(), document.nodes[at].children.end(),
        [&](const auto child) { return document.nodes[child].type == DisaXmlNodeType::Element; });
    if (nested) {
      diagnostics.push_back({"blocking", "INVALID_DISA_SCALAR",
          std::string("SymbolAttachment.") + field + "不能包含子对象", document.nodes[at].path});
      continue;
    }
    const auto text = disa_xml_text(document, node, field, names).value_or("");
    if (std::string_view(field) == "Source") {
      if (auto issue = blob_issue(text))
        diagnostics.push_back({std::move(issue->severity), std::move(issue->code), std::move(issue->message),
                               document.nodes[at].path});
    } else if (std::string_view(field) == "Board") {
      if (trim(text).empty()) diagnostics.push_back({"blocking", "MISSING_OBJECT_REFERENCE",
          "SymbolAttachment.Board必须引用Rectangle", document.nodes[at].path});
    } else {
      const auto value = trim(text);
      if (value != "true" && value != "false" && value != "1" && value != "0")
        diagnostics.push_back({"blocking", "INVALID_DISA_BOOLEAN",
            std::string("SymbolAttachment.") + field + "必须是布尔值", document.nodes[at].path});
    }
  }
  return diagnostics;
}

std::optional<SymbolGraphic> graphic_from_symbol_attachment(
    const DisaSymbolAttachmentRecord& attachment, const DisaSymbolMaps& maps,
    std::vector<DisaDiagnostic>* diagnostics, std::string path, std::size_t max_curve_segments) {
  // 缺失载荷已在Source校验告警，多次投影不重复源告警。
  if (auto issue = blob_issue(attachment.source); issue && issue->severity == "blocking") {
    if (diagnostics) diagnostics->push_back(disa_blocking(std::move(issue->code), std::move(issue->message), path));
    return std::nullopt;
  }
  if (maps.rectangles.find(attachment.board) == maps.rectangles.end()) {
    if (diagnostics) diagnostics->push_back(disa_blocking("MISSING_OBJECT_REFERENCE",
        "附件Board引用的Rectangle不存在", path));
    return std::nullopt;
  }
  DisaSymbolShapeRecord frame{};
  frame.id = attachment.id;
  frame.shape = attachment.board;
  frame.line_width = 0.127;
  frame.line_style = "Dash";
  frame.fill_style = "None";
  auto graphic = graphic_from_symbol_shape(frame, maps, diagnostics, path, max_curve_segments);
  if (graphic && diagnostics) diagnostics->push_back({"warning", "SYMBOL_ATTACHMENT_PLACEHOLDER",
      "仅输出Board占位边框；附件源引用、载荷和布局元数据由GSYM隐藏属性保留，实际附件内容未渲染", std::move(path)});
  return graphic;
}

}  // namespace disa_converter::detail
