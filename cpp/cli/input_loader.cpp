#include "input_loader.hpp"
#include "io_helpers.hpp"
#include "path_utf8.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace disa_converter_cli {
namespace {

constexpr std::size_t kDisaDirectoryMaxFiles = 4096U;

// 输入读取层是 CLI 接触外部文件系统的第一道边界：这里只把路径、
// stdin 或 DISA 目录收敛成受大小约束的内存文本。目录批处理同时限制文件数和总字节数，避免大量
// 小文件绕过单文件 --max-bytes 限制。
struct DirectoryListing {
  bool ok = false;
  std::string message;
  std::vector<std::string> names;
};

struct DisaDirectoryFormat {
  std::string format_id;
  std::string long_extension;
  std::string short_extension;
  std::size_t count = 0;
};

LoadedInput failure(std::string message, bool argument_error = false) {
  LoadedInput input;
  input.message = std::move(message);
  input.argument_error = argument_error;
  return input;
}

std::string lower_ascii(std::string value) {
  for (char& ch : value) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return value;
}

bool ends_with(std::string_view value, std::string_view suffix) {
  return value.size() >= suffix.size() && value.substr(value.size() - suffix.size()) == suffix;
}

LoadedInput read_stdin_bounded(std::size_t max_bytes) {
  LoadedInput input;
  const auto status = read_stream_bounded(std::cin, input.content, max_bytes);
  if (status == StreamReadStatus::LimitExceeded) return failure("stdin exceeds --max-bytes limit");
  if (status == StreamReadStatus::ReadError) return failure("Unable to read stdin");
  input.ok = true;
  input.source_bytes = input.content.size();
  return input;
}

LoadedInput read_regular_file_bounded(const std::filesystem::path& path, std::size_t max_bytes) {
  std::error_code error;
  const auto size = std::filesystem::file_size(path, error);
  if (error) return failure("Unable to read input file size: " + path_to_utf8(path));
  if (size > max_bytes) return failure("Input file exceeds --max-bytes limit: " + path_to_utf8(path));
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return failure("Unable to open input file: " + path_to_utf8(path));
  LoadedInput input;
  input.content.reserve(static_cast<std::size_t>(size));
  const auto status = read_stream_bounded(stream, input.content, max_bytes);
  if (status == StreamReadStatus::LimitExceeded) {
    return failure("Input file exceeds --max-bytes limit: " + path_to_utf8(path));
  }
  if (status == StreamReadStatus::ReadError) {
    return failure("Unable to read input file: " + path_to_utf8(path));
  }
  input.source_bytes = input.content.size();
  input.ok = true;
  return input;
}

DirectoryListing directory_file_names(const std::filesystem::path& path) {
  DirectoryListing listing;
  std::error_code error;
  std::filesystem::directory_iterator iterator(path, error);
  if (error) {
    listing.message = "Unable to enumerate input directory: " + path_to_utf8(path) + ": " + error.message();
    return listing;
  }
  const std::filesystem::directory_iterator end;
  // 目录遍历只记录文件名并做稳定排序，实际读取时再与原目录拼接；这样不同文件系统的遍历顺序
  // 不会改变导出 artifact 顺序，也不会让回归测试依赖平台偶然行为。
  while (iterator != end) {
    std::error_code entry_error;
    if (iterator->is_regular_file(entry_error)) {
      if (listing.names.size() >= kDisaDirectoryMaxFiles) {
        listing.message = "DISA directory exceeds file count limit: " +
                          std::to_string(kDisaDirectoryMaxFiles) + " files.";
        return listing;
      }
      listing.names.push_back(path_to_utf8(iterator->path().filename()));
    } else if (entry_error) {
      listing.message = "Unable to inspect directory entry: " + path_to_utf8(iterator->path()) + ": " +
                        entry_error.message();
      return listing;
    }
    iterator.increment(error);
    if (error) {
      listing.message = "Unable to enumerate input directory: " + path_to_utf8(path) + ": " + error.message();
      return listing;
    }
  }
  std::sort(listing.names.begin(), listing.names.end());
  listing.ok = true;
  return listing;
}

bool matches_xml_family(std::string_view name, std::string_view long_extension, std::string_view short_extension) {
  const auto lower = lower_ascii(std::string(name));
  if (ends_with(lower, ".json.dsym") || ends_with(lower, ".json.dfoo")) return false;
  return ends_with(lower, long_extension) || ends_with(lower, short_extension);
}

std::size_t count_extension(const std::vector<std::string>& names, std::string_view long_extension,
                            std::string_view short_extension) {
  return static_cast<std::size_t>(std::count_if(names.begin(), names.end(), [&](const std::string& name) {
    return matches_xml_family(name, long_extension, short_extension);
  }));
}

std::optional<std::string> resolve_disa_batch_format(const InputLoadOptions& options,
                                                     const std::vector<std::string>& names,
                                                     std::string& message) {
  // auto 模式只在 XML DSYM/DFOO 两个家族间判定；短后缀兼容客户文件，但显式排除退役的 JSON 后缀。
  const DisaDirectoryFormat formats[] = {
      {"disa-xml-dsym", ".xml.dsym", ".dsym", count_extension(names, ".xml.dsym", ".dsym")},
      {"disa-xml-dfoo", ".xml.dfoo", ".dfoo", count_extension(names, ".xml.dfoo", ".dfoo")},
  };
  for (const auto& format : formats) {
    if (options.input_format == format.format_id) {
      if (format.count == 0) {
        message = "No XML " + format.short_extension + " files found in directory \"" + options.input + "\".";
        return std::nullopt;
      }
      return format.format_id;
    }
  }
  if (options.input_format != "auto") {
    message = "Directory input only supports DISA XML DSYM/DFOO input formats.";
    return std::nullopt;
  }
  std::optional<std::string> selected;
  for (const auto& format : formats) {
    if (format.count == 0) continue;
    if (selected) {
      message = "Directory input contains multiple DISA file families; pass --input-format explicitly.";
      return std::nullopt;
    }
    selected = format.format_id;
  }
  if (selected) return selected;
  message = "No DISA DSYM/DFOO files found in directory \"" + options.input + "\".";
  return std::nullopt;
}

const DisaDirectoryFormat* directory_format(std::string_view format_id) {
  static const DisaDirectoryFormat formats[] = {
      {"disa-xml-dsym", ".xml.dsym", ".dsym", 0},
      {"disa-xml-dfoo", ".xml.dfoo", ".dfoo", 0},
  };
  for (const auto& format : formats) {
    if (format.format_id == format_id) return &format;
  }
  return nullptr;
}

LoadedInput read_disa_directory_bounded(const std::filesystem::path& path, const InputLoadOptions& options) {
  if (options.command != "convert") return failure("Directory input is only supported for convert.", true);
  std::string message;
  const auto listing = directory_file_names(path);
  if (!listing.ok) return failure(listing.message);
  const auto format = resolve_disa_batch_format(options, listing.names, message);
  if (!format) return failure(message, true);
  const auto* selected = directory_format(*format);
  if (selected == nullptr) {
    return failure("Directory input only supports DISA XML DSYM/DFOO input formats.", true);
  }

  LoadedInput input;
  input.ok = true;
  input.batch_format = *format;
  input.directory_name = path_to_utf8(path.filename()).empty() ? "disa-batch" : path_to_utf8(path.filename());
  for (const auto& name : listing.names) {
    // 每个 DISA 文件先受单文件上限约束，再计入目录总量；两层限制分别覆盖单个异常大文件和大量
    // 小文件累积耗尽内存这两类输入风险。
    if (!matches_xml_family(name, selected->long_extension, selected->short_extension)) continue;
    auto file = read_regular_file_bounded(path / path_from_utf8(name), options.max_bytes);
    if (!file.ok) return file;
    if (file.source_bytes > options.max_bytes - input.source_bytes) {
      return failure("Input exceeds " + std::to_string(options.max_bytes) + " bytes: " +
                     std::to_string(input.source_bytes + file.source_bytes) + " bytes received.");
    }
    input.source_bytes += file.source_bytes;
    input.batch_files.push_back({name, std::move(file.content)});
  }
  return input;
}

}  // namespace

LoadedInput load_input_bounded(const InputLoadOptions& options) {
  if (options.input == "-") return read_stdin_bounded(options.max_bytes);
  const auto path = path_from_utf8(options.input);
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    if (error) return failure("Unable to inspect input path: " + path_to_utf8(path) + ": " + error.message());
    return failure("Input file does not exist: " + path_to_utf8(path));
  }
  if (std::filesystem::is_directory(path, error)) return read_disa_directory_bounded(path, options);
  if (error) return failure("Unable to inspect input path: " + path_to_utf8(path) + ": " + error.message());
  return read_regular_file_bounded(path, options.max_bytes);
}

}  // namespace disa_converter_cli
