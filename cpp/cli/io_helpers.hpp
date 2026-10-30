#pragma once

#include "path_utf8.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <array>
#include <filesystem>
#include <istream>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter_cli {

enum class StreamReadStatus { Ok, LimitExceeded, ReadError };

inline StreamReadStatus read_stream_bounded(std::istream& stream, std::string& content,
                                          std::size_t max_bytes) {
  if (content.size() > max_bytes) return StreamReadStatus::LimitExceeded;
  std::array<char, 64U * 1024U> buffer{};
  while (true) {
    const auto remaining = max_bytes - content.size();
    // 多读一个字节识别实际超限，避免文件增长绕过读取前的大小检查。
    const auto request = remaining < buffer.size() ? remaining + 1U : buffer.size();
    stream.read(buffer.data(), static_cast<std::streamsize>(request));
    const auto received = static_cast<std::size_t>(stream.gcount());
    if (received > remaining) return StreamReadStatus::LimitExceeded;
    content.append(buffer.data(), received);
    if (stream.bad() || (stream.fail() && !stream.eof())) return StreamReadStatus::ReadError;
    if (stream.eof()) return StreamReadStatus::Ok;
  }
}

inline bool write_stream_checked(std::ostream& stream, std::string_view content) {
  stream.write(content.data(), static_cast<std::streamsize>(content.size()));
  if (!stream) return false;
  stream.flush();
  return static_cast<bool>(stream);
}

#ifdef _WIN32
inline std::array<DWORD, 3> file_identity(const std::filesystem::path& path) {
  const auto handle = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
      FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (handle == INVALID_HANDLE_VALUE)
    throw std::runtime_error("Unable to inspect file: " + path_to_utf8(path));
  BY_HANDLE_FILE_INFORMATION information{};
  const bool inspected = GetFileInformationByHandle(handle, &information) != 0;
  const bool closed = CloseHandle(handle) != 0;
  if (!inspected || !closed)
    throw std::runtime_error("Unable to inspect file: " + path_to_utf8(path));
  return {information.dwVolumeSerialNumber, information.nFileIndexHigh, information.nFileIndexLow};
}
#endif

inline void reject_input_aliases(const std::vector<std::filesystem::path>& sources,
                                const std::vector<std::filesystem::path>& targets) {
#ifdef _WIN32
  // 文件身份覆盖大小写、8.3、硬链接及默认 NTFS 流别名，路径字符串无法可靠判同。
  std::set<std::array<DWORD, 3>> source_ids;
  for (const auto& source : sources) source_ids.insert(file_identity(source));
#else
  std::set<std::filesystem::path> source_paths;
  std::vector<std::filesystem::path> linked_sources;
  for (const auto& source : sources) {
    std::error_code error;
    auto canonical = std::filesystem::canonical(source, error);
    if (error) throw std::runtime_error("Unable to inspect input file: " + path_to_utf8(source));
    source_paths.insert(std::move(canonical));
    const auto link_count = std::filesystem::hard_link_count(source, error);
    if (error) throw std::runtime_error("Unable to inspect input file: " + path_to_utf8(source));
    if (link_count > 1U) linked_sources.push_back(source);
  }
#endif
  // 全部目标统一预检，防止后面的 alias 错误发生前已经写入前面的产物。
  for (const auto& target : targets) {
    std::error_code error;
#ifdef _WIN32
    // 新建命名流也属于同一文件，先检查其宿主文件，避免只保护已存在的流。
    const auto filename = target.filename().native();
    const auto separator = filename.find(L':');
    const auto identity_path = separator == std::wstring::npos ? target :
        target.parent_path() / std::filesystem::path(filename.substr(0, separator));
#else
    const auto& identity_path = target;
#endif
    const bool exists = std::filesystem::exists(identity_path, error);
    if (error) throw std::runtime_error("Unable to inspect output file: " + path_to_utf8(target));
    if (!exists) continue;
#ifdef _WIN32
    if (source_ids.find(file_identity(identity_path)) != source_ids.end())
      throw std::runtime_error("Output file is the same as an input file: " + path_to_utf8(target));
#else
    const auto canonical = std::filesystem::canonical(target, error);
    if (error) throw std::runtime_error("Unable to inspect output file: " + path_to_utf8(target));
    if (source_paths.find(canonical) != source_paths.end()) {
      throw std::runtime_error("Output file is the same as an input file: " + path_to_utf8(target));
    }
    // 普通输出按路径索引查找，只有多硬链接文件需要逐个比较文件身份。
    const auto link_count = std::filesystem::hard_link_count(target, error);
    if (error) throw std::runtime_error("Unable to inspect output file: " + path_to_utf8(target));
    if (link_count <= 1U) continue;
    for (const auto& source : linked_sources) {
      const bool same = std::filesystem::equivalent(source, target, error);
      if (error) throw std::runtime_error("Unable to compare input and output paths: " +
                                          path_to_utf8(target));
      if (same) throw std::runtime_error("Output file is the same as an input file: " +
                                         path_to_utf8(target));
    }
#endif
  }
}

}  // namespace disa_converter_cli
