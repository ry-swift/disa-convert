#include "input_loader.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace kicad_interop_cli {
namespace {

constexpr std::size_t kDisaDirectoryMaxFiles = 4096U;

// 输入读取层是 CLI 接触外部文件系统的第一道边界：这里不解释 KiCad/DISA 业务格式，只把路径、
// stdin 或 DSYM 目录收敛成受大小约束的内存文本。目录批处理同时限制文件数和总字节数，避免大量
// 小 DSYM 文件绕过单文件 --max-bytes 限制。
struct DirectoryListing {
  bool ok = false;
  std::string message;
  std::vector<std::string> names;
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
  char ch = 0;
  while (std::cin.get(ch)) {
    if (input.content.size() >= max_bytes) return failure("stdin exceeds --max-bytes limit");
    input.content.push_back(ch);
  }
  input.ok = true;
  input.source_bytes = input.content.size();
  return input;
}

LoadedInput read_regular_file_bounded(const std::filesystem::path& path, std::size_t max_bytes) {
  std::error_code error;
  const auto size = std::filesystem::file_size(path, error);
  if (error) return failure("Unable to read input file size: " + path.string());
  if (size > max_bytes) return failure("Input file exceeds --max-bytes limit: " + path.string());
  std::ifstream stream(path, std::ios::binary);
  if (!stream) return failure("Unable to open input file: " + path.string());
  std::ostringstream buffer;
  buffer << stream.rdbuf();
  LoadedInput input;
  input.content = buffer.str();
  input.source_bytes = input.content.size();
  input.ok = true;
  return input;
}

DirectoryListing directory_file_names(const std::filesystem::path& path) {
  DirectoryListing listing;
  std::error_code error;
  std::filesystem::directory_iterator iterator(path, error);
  if (error) {
    listing.message = "Unable to enumerate input directory: " + path.string() + ": " + error.message();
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
      listing.names.push_back(iterator->path().filename().string());
    } else if (entry_error) {
      listing.message = "Unable to inspect directory entry: " + iterator->path().string() + ": " +
                        entry_error.message();
      return listing;
    }
    iterator.increment(error);
    if (error) {
      listing.message = "Unable to enumerate input directory: " + path.string() + ": " + error.message();
      return listing;
    }
  }
  std::sort(listing.names.begin(), listing.names.end());
  listing.ok = true;
  return listing;
}

std::size_t count_extension(const std::vector<std::string>& names, std::string_view extension) {
  return static_cast<std::size_t>(std::count_if(names.begin(), names.end(), [&](const std::string& name) {
    return ends_with(lower_ascii(name), extension);
  }));
}

std::optional<std::string> resolve_disa_batch_format(const InputLoadOptions& options,
                                                     const std::vector<std::string>& names,
                                                     std::string& message) {
  // auto 模式必须从目录内容推导出唯一 DSYM 方言；JSON/XML 混用会让同一次 convert 请求对应两套
  // 解析合同，因此要求调用方显式拆分或指定格式。
  const auto json_count = count_extension(names, ".json.dsym");
  const auto xml_count = count_extension(names, ".xml.dsym");
  if (options.input_format == "disa-json-dsym") {
    if (json_count == 0) message = "No .json.dsym files found in directory \"" + options.input + "\".";
    return json_count == 0 ? std::nullopt : std::optional<std::string>("disa-json-dsym");
  }
  if (options.input_format == "disa-xml-dsym") {
    if (xml_count == 0) message = "No .xml.dsym files found in directory \"" + options.input + "\".";
    return xml_count == 0 ? std::nullopt : std::optional<std::string>("disa-xml-dsym");
  }
  if (options.input_format != "auto") {
    message = "Directory input only supports DISA JSON/XML DSYM input formats.";
    return std::nullopt;
  }
  if (json_count > 0 && xml_count > 0) {
    message = "Directory input contains both .json.dsym and .xml.dsym files; pass --input-format explicitly.";
    return std::nullopt;
  }
  if (json_count > 0) return "disa-json-dsym";
  if (xml_count > 0) return "disa-xml-dsym";
  message = "No DISA DSYM files found in directory \"" + options.input + "\".";
  return std::nullopt;
}

LoadedInput read_disa_directory_bounded(const std::filesystem::path& path, const InputLoadOptions& options) {
  if (options.command != "convert") return failure("Directory input is only supported for convert.", true);
  std::string message;
  const auto listing = directory_file_names(path);
  if (!listing.ok) return failure(listing.message);
  const auto format = resolve_disa_batch_format(options, listing.names, message);
  if (!format) return failure(message, true);
  const std::string extension = *format == "disa-json-dsym" ? ".json.dsym" : ".xml.dsym";

  LoadedInput input;
  input.ok = true;
  input.batch_format = *format;
  input.directory_name = path.filename().string().empty() ? "disa-batch" : path.filename().string();
  for (const auto& name : listing.names) {
    // 每个 DSYM 先受单文件上限约束，再计入目录总量；两层限制分别覆盖单个异常大文件和大量
    // 小文件累积耗尽内存这两类输入风险。
    if (!ends_with(lower_ascii(name), extension)) continue;
    auto file = read_regular_file_bounded(path / name, options.max_bytes);
    if (!file.ok) return file;
    if (input.source_bytes + file.source_bytes > options.max_bytes) {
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
  const std::filesystem::path path(options.input);
  std::error_code error;
  if (!std::filesystem::exists(path, error)) {
    if (error) return failure("Unable to inspect input path: " + path.string() + ": " + error.message());
    return failure("Input file does not exist: " + path.string());
  }
  if (std::filesystem::is_directory(path, error)) return read_disa_directory_bounded(path, options);
  if (error) return failure("Unable to inspect input path: " + path.string() + ": " + error.message());
  return read_regular_file_bounded(path, options.max_bytes);
}

}  // namespace kicad_interop_cli
