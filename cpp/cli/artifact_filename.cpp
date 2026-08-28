#include "artifact_filename.hpp"

#include <cctype>
#include <stdexcept>
#include <string>

namespace disa_converter_cli {
namespace {

// artifact 最终交付给 Windows x64 PC 环境；设备名判断必须大小写不敏感，并且要把 CON.txt 这类
// “保留名 + 扩展名”的形式也视为非法文件名。
std::string upper_ascii(std::string_view value) {
  std::string out;
  out.reserve(value.size());
  for (const char ch : value) {
    out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
  }
  return out;
}

bool contains_forbidden_windows_filename_char(std::string_view value) {
  for (const char ch : value) {
    const auto byte = static_cast<unsigned char>(ch);
    if (byte < 0x20) return true;
    switch (ch) {
      case '<':
      case '>':
      case ':':
      case '"':
      case '/':
      case '\\':
      case '|':
      case '?':
      case '*':
        return true;
      default:
        break;
    }
  }
  return false;
}

bool is_reserved_windows_device_name(std::string_view value) {
  const auto dot = value.find('.');
  const auto stem = upper_ascii(dot == std::string_view::npos ? value : value.substr(0, dot));
  if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
      stem == "CONIN$" || stem == "CONOUT$") {
    return true;
  }
  if (stem.size() == 4U && (stem.rfind("COM", 0) == 0 || stem.rfind("LPT", 0) == 0)) {
    return stem[3] >= '1' && stem[3] <= '9';
  }
  return false;
}

}  // namespace

std::optional<std::string> artifact_filename_error(std::string_view value) {
  if (value.empty()) return "filename must not be empty";
  if (value == "." || value == "..") return "filename must not be . or ..";
  if (value.back() == ' ' || value.back() == '.') {
    return "filename must not end with a space or dot";
  }
  if (contains_forbidden_windows_filename_char(value)) {
    return "filename contains a path separator, control character, or Windows-forbidden character";
  }
  // Windows 设备名即使带扩展名也不能作为普通文件创建；目录批量写入前必须统一拦截，避免前几个
  // artifact 已落盘后才在某个保留名上失败。
  if (is_reserved_windows_device_name(value)) return "filename uses a reserved Windows device name";
  return std::nullopt;
}

std::string safe_artifact_filename(std::string value) {
  if (value.empty()) value = "artifact";
  if (const auto error = artifact_filename_error(value)) {
    throw std::runtime_error("Unsafe artifact filename \"" + value + "\": " + *error);
  }
  return value;
}

}  // namespace disa_converter_cli
