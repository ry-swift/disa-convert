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

inline std::filesystem::path canonical_file_path(const std::filesystem::path& path,
                                                std::error_code& error) {
  auto canonical = std::filesystem::canonical(path, error);
  if (error) return {};
#ifdef _WIN32
  // canonical 未必展开 Windows 8.3 别名，必须统一成长文件名后比较。
  const auto required = GetLongPathNameW(canonical.c_str(), nullptr, 0);
  if (required == 0U) {
    error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
    return {};
  }
  std::wstring long_path(required, L'\0');
  const auto written = GetLongPathNameW(canonical.c_str(), long_path.data(), required);
  if (written == 0U || written >= required) {
    error = std::error_code(static_cast<int>(written == 0U ? GetLastError() : ERROR_INSUFFICIENT_BUFFER),
                            std::system_category());
    return {};
  }
  long_path.resize(written);
  return std::filesystem::path(std::move(long_path));
#else
  return canonical;
#endif
}

inline void reject_input_aliases(const std::vector<std::filesystem::path>& sources,
                                const std::vector<std::filesystem::path>& targets) {
  const auto less = [](const std::filesystem::path& left, const std::filesystem::path& right) {
#ifdef _WIN32
    return CompareStringOrdinal(left.c_str(), static_cast<int>(left.native().size()),
                                right.c_str(), static_cast<int>(right.native().size()), TRUE) == CSTR_LESS_THAN;
#else
    return left < right;
#endif
  };
  std::set<std::filesystem::path, decltype(less)> source_paths(less);
  std::vector<std::filesystem::path> linked_sources;
  for (const auto& source : sources) {
    std::error_code error;
    auto canonical = canonical_file_path(source, error);
    if (error) throw std::runtime_error("Unable to inspect input file: " + path_to_utf8(source));
    source_paths.insert(std::move(canonical));
    const auto link_count = std::filesystem::hard_link_count(source, error);
    if (error) throw std::runtime_error("Unable to inspect input file: " + path_to_utf8(source));
    if (link_count > 1U) linked_sources.push_back(source);
  }
  // 全部目标统一预检，防止后面的 alias 错误发生前已经写入前面的产物。
  for (const auto& target : targets) {
    std::error_code error;
    const bool exists = std::filesystem::exists(target, error);
    if (error) throw std::runtime_error("Unable to inspect output file: " + path_to_utf8(target));
    if (!exists) continue;
    const auto canonical = canonical_file_path(target, error);
    if (error) throw std::runtime_error("Unable to inspect output file: " + path_to_utf8(target));
    if (source_paths.contains(canonical)) {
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
  }
}

}  // namespace disa_converter_cli
