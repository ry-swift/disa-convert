#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/formats.hpp"

#include "artifact_filename.hpp"
#include "input_loader.hpp"
#include "io_helpers.hpp"
#include "path_utf8.hpp"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#endif

#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

struct CliOptions {
  bool convert = false;
  bool help = false;
  bool version = false;
  std::string input = "-";
  std::optional<std::string> output;
  std::string input_format = "auto";
  std::string output_format = "auto";
  std::size_t max_bytes = disa_converter::kDefaultConversionMaxBytes;
  std::size_t max_curve_segments = disa_converter::kDefaultCurveSegments;
};

struct ParseOutcome {
  CliOptions options;
  std::optional<disa_converter::CliResult> error;
};

std::vector<std::string> command_line_arguments(int argc, char** argv) {
#ifdef _WIN32
  int wide_argc = 0;
  wchar_t** wide_argv = CommandLineToArgvW(GetCommandLineW(), &wide_argc);
  if (wide_argv != nullptr) {
    std::vector<std::string> args;
    for (int index = 1; index < wide_argc; ++index) {
      const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[index], -1,
                                           nullptr, 0, nullptr, nullptr);
      if (size <= 1) {
        args.emplace_back();
        continue;
      }
      std::string value(static_cast<std::size_t>(size), '\0');
      (void)WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[index], -1,
                                value.data(), size, nullptr, nullptr);
      value.pop_back();
      args.push_back(std::move(value));
    }
    LocalFree(wide_argv);
    return args;
  }
#endif
  std::vector<std::string> args;
  for (int index = 1; index < argc; ++index) args.emplace_back(argv[index]);
  return args;
}

std::optional<std::size_t> parse_size(std::string_view value) {
  if (value.empty()) return std::nullopt;
  std::size_t parsed = 0;
  for (char ch : value) {
    if (ch < '0' || ch > '9') return std::nullopt;
    const auto digit = static_cast<std::size_t>(ch - '0');
    if (parsed > (std::numeric_limits<std::size_t>::max() - digit) / 10U) return std::nullopt;
    parsed = parsed * 10U + digit;
  }
  return parsed;
}

ParseOutcome parse_args(const std::vector<std::string>& args) {
  ParseOutcome outcome;
  std::size_t index = 0;
  if (!args.empty() && args.front() == "convert") {
    outcome.options.convert = true;
    index = 1;
  } else if (!args.empty() && !args.front().empty() && args.front().front() != '-') {
    outcome.error = disa_converter::argument_error_result("Unknown command: " + args.front());
    return outcome;
  }

  auto value_after = [&](std::string_view option) -> std::optional<std::string> {
    if (index + 1U >= args.size()) {
      outcome.error = disa_converter::argument_error_result("Missing value for " + std::string(option));
      return std::nullopt;
    }
    ++index;
    return args[index];
  };

  bool seen_input = false;
  bool seen_output = false;
  bool seen_input_format = false;
  bool seen_output_format = false;
  bool seen_max_bytes = false;
  bool seen_max_curve_segments = false;
  for (; index < args.size() && !outcome.error; ++index) {
    const auto& arg = args[index];
    auto duplicate = [&](bool& seen) {
      if (seen) {
        outcome.error = disa_converter::argument_error_result("Duplicate option: " + arg);
        return true;
      }
      seen = true;
      return false;
    };
    if (arg == "--help" || arg == "-h") {
      outcome.options.help = true;
    } else if (arg == "--version") {
      outcome.options.version = true;
    } else if (arg == "--input" || arg == "-i") {
      if (duplicate(seen_input)) break;
      const auto value = value_after(arg);
      if (value) outcome.options.input = *value;
    } else if (arg == "--output" || arg == "-o") {
      if (duplicate(seen_output)) break;
      const auto value = value_after(arg);
      if (value) outcome.options.output = *value;
    } else if (arg == "--input-format") {
      if (duplicate(seen_input_format)) break;
      const auto value = value_after(arg);
      if (value && disa_converter::is_retired_json_input_format(*value)) {
        outcome.error = disa_converter::argument_error_result(std::string(disa_converter::kJsonDisaRetiredMessage));
      } else if (value && disa_converter::is_supported_input_format(*value)) outcome.options.input_format = *value;
      else if (value) outcome.error = disa_converter::argument_error_result("Unsupported --input-format value: " + *value);
    } else if (arg == "--format" || arg == "-f") {
      if (duplicate(seen_output_format)) break;
      const auto value = value_after(arg);
      if (value && disa_converter::is_supported_output_format(*value)) outcome.options.output_format = *value;
      else if (value) outcome.error = disa_converter::argument_error_result("Unsupported --format value: " + *value);
    } else if (arg == "--max-bytes") {
      if (duplicate(seen_max_bytes)) break;
      const auto value = value_after(arg);
      if (!value) break;
      const auto parsed = parse_size(*value);
      if (!parsed) outcome.error = disa_converter::argument_error_result("--max-bytes must be a non-negative integer");
      else outcome.options.max_bytes = *parsed;
    } else if (arg == "--max-curve-segments") {
      if (duplicate(seen_max_curve_segments)) break;
      const auto value = value_after(arg);
      if (!value) break;
      const auto parsed = parse_size(*value);
      if (!parsed || *parsed == 0 || *parsed > disa_converter::kMaxCurveSegments)
        outcome.error = disa_converter::argument_error_result("--max-curve-segments must be an integer in 1..1048576");
      else outcome.options.max_curve_segments = *parsed;
    } else {
      outcome.error = disa_converter::argument_error_result("Unknown option: " + arg);
    }
  }
  if (!outcome.error && !outcome.options.help && !outcome.options.version && !outcome.options.convert) {
    outcome.error = disa_converter::argument_error_result("The convert command is required.");
  }
  return outcome;
}

disa_converter::CliResult write_artifacts(disa_converter::CliResult result, const CliOptions& options,
                                        const disa_converter_cli::LoadedInput& input) {
  if (!result.ok || result.artifacts.empty() || !options.output || *options.output == "-") return result;
  for (const auto& artifact : result.artifacts) {
    (void)disa_converter_cli::safe_artifact_filename(artifact.filename);
  }
#ifdef _WIN32
  // Windows 的文件名比较包含 Unicode 大小写；必须在第一份产物写入之前统一检查。
  const auto less = [](const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_LESS_THAN;
  };
  std::set<std::wstring, decltype(less)> names(less);
  for (const auto& artifact : result.artifacts)
    if (!names.insert(disa_converter_cli::path_from_utf8(artifact.filename).native()).second)
      throw std::runtime_error("Output filename collision: " + artifact.filename);
#endif

  const auto output_path = disa_converter_cli::path_from_utf8(*options.output);
  std::error_code error;
  const bool output_exists = std::filesystem::exists(output_path, error);
  if (error) throw std::runtime_error("Unable to inspect output path: " +
                                      disa_converter_cli::path_to_utf8(output_path));
  const bool use_directory = result.artifacts.size() > 1U ||
                             (output_exists && std::filesystem::is_directory(output_path, error));
  if (error) throw std::runtime_error("Unable to inspect output path: " +
                                      disa_converter_cli::path_to_utf8(output_path));
  std::vector<std::filesystem::path> targets;
  for (const auto& artifact : result.artifacts) {
    targets.push_back(use_directory ? output_path / disa_converter_cli::path_from_utf8(
                                                    disa_converter_cli::safe_artifact_filename(artifact.filename))
                                    : output_path);
  }
  std::vector<std::filesystem::path> sources;
  if (options.input != "-") {
    const auto source_path = disa_converter_cli::path_from_utf8(options.input);
    if (input.batch_format) {
      for (const auto& file : input.batch_files) {
        sources.push_back(source_path / disa_converter_cli::path_from_utf8(file.file_name));
      }
    } else {
      sources.push_back(source_path);
    }
  }
  disa_converter_cli::reject_input_aliases(sources, targets);
  if (use_directory) {
    std::filesystem::create_directories(output_path, error);
    if (error) throw std::runtime_error("Unable to create output directory: " +
                                        disa_converter_cli::path_to_utf8(output_path));
  } else {
    if (output_path.has_parent_path()) {
      std::filesystem::create_directories(output_path.parent_path(), error);
      if (error) throw std::runtime_error("Unable to create output parent: " +
                                          disa_converter_cli::path_to_utf8(output_path.parent_path()));
    }
  }
  for (std::size_t index = 0; index < result.artifacts.size(); ++index) {
    const auto& target = targets[index];
    std::ofstream stream(target, std::ios::binary);
    if (!stream) throw std::runtime_error("Unable to open output file: " + disa_converter_cli::path_to_utf8(target));
    if (!disa_converter_cli::write_stream_checked(stream, result.artifacts[index].content)) {
      throw std::runtime_error("Unable to write output file: " + disa_converter_cli::path_to_utf8(target));
    }
    stream.close();
    if (!stream) throw std::runtime_error("Unable to close output file: " + disa_converter_cli::path_to_utf8(target));
    result.output_files.push_back(disa_converter_cli::path_to_utf8(target));
  }
  for (auto& artifact : result.artifacts) artifact.content.clear();
  return result;
}

int emit(const disa_converter::CliResult& result, std::string_view summary = {}) {
  std::cout << disa_converter::result_to_json(result) << '\n';
  if (!summary.empty()) std::cerr << summary << '\n';
  return result.exit_code;
}

}  // namespace

int main(int argc, char** argv) {
  const auto args = command_line_arguments(argc, argv);
  const auto parsed = parse_args(args);
  if (parsed.error) return emit(*parsed.error, parsed.error->diagnostics.front().message);
  if (parsed.options.version) return emit(disa_converter::version_result(), "disa-converter");
  if (parsed.options.help) return emit(disa_converter::help_result(), "disa-converter convert --help");

  const auto input = disa_converter_cli::load_input_bounded({
      "convert", parsed.options.input, parsed.options.input_format, parsed.options.max_bytes,
  });
  if (!input.ok) {
    const auto error = input.argument_error ? disa_converter::argument_error_result(input.message)
                                            : disa_converter::io_error_result(input.message);
    return emit(error, input.message);
  }

  try {
    disa_converter::ConversionRequest request{};
    request.input_name = parsed.options.input;
    request.input_format = input.batch_format.value_or(parsed.options.input_format);
    request.output_format = parsed.options.output_format;
    request.batch_files = input.batch_files;
    request.input_directory_name = input.directory_name;
    request.source_bytes = input.source_bytes;
    request.max_bytes = parsed.options.max_bytes;
    request.max_curve_segments = parsed.options.max_curve_segments;
    auto result = disa_converter::run_conversion(request, input.content);
    result = write_artifacts(std::move(result), parsed.options, input);
    return emit(result, result.ok ? "ok" : "conversion failed");
  } catch (const std::exception& error) {
    return emit(disa_converter::io_error_result(error.what()), error.what());
  }
}
