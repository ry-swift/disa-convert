#include "input_loader.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace kicad_interop_cli {
namespace {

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

std::vector<std::string> directory_file_names(const std::filesystem::path& path) {
  std::vector<std::string> names;
  for (const auto& entry : std::filesystem::directory_iterator(path)) {
    std::error_code error;
    if (entry.is_regular_file(error)) names.push_back(entry.path().filename().string());
  }
  std::sort(names.begin(), names.end());
  return names;
}

std::size_t count_extension(const std::vector<std::string>& names, std::string_view extension) {
  return static_cast<std::size_t>(std::count_if(names.begin(), names.end(), [&](const std::string& name) {
    return ends_with(lower_ascii(name), extension);
  }));
}

std::optional<std::string> resolve_disa_batch_format(const InputLoadOptions& options,
                                                     const std::vector<std::string>& names,
                                                     std::string& message) {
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
  const auto names = directory_file_names(path);
  const auto format = resolve_disa_batch_format(options, names, message);
  if (!format) return failure(message, true);
  const std::string extension = *format == "disa-json-dsym" ? ".json.dsym" : ".xml.dsym";

  LoadedInput input;
  input.ok = true;
  input.batch_format = *format;
  input.directory_name = path.filename().string().empty() ? "disa-batch" : path.filename().string();
  for (const auto& name : names) {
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
  if (!std::filesystem::exists(path, error)) return failure("Input file does not exist: " + path.string());
  if (std::filesystem::is_directory(path, error)) return read_disa_directory_bounded(path, options);
  return read_regular_file_bounded(path, options.max_bytes);
}

}  // namespace kicad_interop_cli
