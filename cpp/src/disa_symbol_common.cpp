#include "disa_symbol_common.hpp"

#include <cctype>

namespace disa_converter::detail {

DisaDiagnostic disa_blocking(std::string code, std::string message, std::string path) {
  return {"blocking", std::move(code), std::move(message), std::move(path)};
}

std::string lower_ascii(std::string value) {
  for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

std::string project_disa_pin_name(std::string_view name, std::vector<DisaDiagnostic>* diagnostics, std::string path) {
  if (name.find('~') == std::string_view::npos) return std::string(name);
  bool legacy = false, native = false, ambiguous = false;
  for (std::size_t i = 0; i < name.size() && !ambiguous;) {
    if (name[i] != '~') {
      if (name[i] == '{' || name[i] == '}') ambiguous = true;
      ++i;
      continue;
    }
    if (i + 1 < name.size() && name[i + 1] == '{') {
      native = true;
      const auto start = i + 2;
      i = start;
      std::size_t depth = 1;
      while (i < name.size() && depth) {
        if (name[i] == '~' && (i + 2 >= name.size() || name[i + 1] != '{' || name[i + 2] == '}'))
          ambiguous = true;
        if (name[i] == '{') ++depth;
        else if (name[i] == '}') --depth;
        ++i;
      }
      if (depth || i == start + 1) ambiguous = true;
    } else {
      legacy = true;
      const auto end = name.find('~', i + 1);
      if (end == std::string_view::npos || end == i + 1) ambiguous = true;
      else i = end + 1;
    }
  }
  ambiguous = ambiguous || (legacy && (native || name.find_first_of("{}") != std::string_view::npos));
  // 波浪号配对是历史导出器约定；整串确认后才转换，避免错误标记造成半转换。
  if (ambiguous) {
    if (diagnostics) diagnostics->push_back({"warning", "PIN_NAME_OVERLINE_UNPARSED",
        "引脚名上划线标记存在歧义，整串保留原文；目标显示未确认", std::move(path)});
    return std::string(name);
  }
  if (!legacy) return std::string(name);
  std::string result;
  result.reserve(name.size());
  bool overline = false;
  for (const char ch : name) {
    if (ch != '~') result.push_back(ch);
    else {
      result += overline ? "}" : "~{";
      overline = !overline;
    }
  }
  if (diagnostics) diagnostics->push_back({"warning", "PIN_NAME_OVERLINE_COMPATIBILITY",
      "引脚名按历史成对波浪号约定转换为局部上划线；目标编辑器显示尚未验证", std::move(path)});
  return result;
}

std::string disa_attribute_value(const std::unordered_map<std::string, DisaSymbolAttributeRecord>& attributes,
                                 const std::optional<std::string>& reference, DisaSymbolPackage& package,
                                 std::string path) {
  if (!reference || reference->empty()) {
    package.diagnostics.push_back(disa_blocking(
        "MISSING_OBJECT_REFERENCE", "DISA pin is missing a required attribute reference.", std::move(path)));
    return {};
  }
  const auto found = attributes.find(*reference);
  if (found == attributes.end()) {
    package.diagnostics.push_back(
        disa_blocking("MISSING_OBJECT_REFERENCE", "DISA pin references a missing SymbolAttribute: " + *reference,
                      std::move(path)));
    return {};
  }
  return found->second.value;
}

}  // namespace disa_converter::detail
