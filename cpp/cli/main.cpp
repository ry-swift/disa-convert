#include "disa_converter/converter.hpp"
#include "disa_converter/core_contract.hpp"
#include "disa_converter/formats.hpp"

#include "artifact_filename.hpp"
#include "input_loader.hpp"

#include <cctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::size_t kDefaultMaxBytes = 32U * 1024U * 1024U;

struct CliOptions {
  bool convert = false;
  bool help = false;
  bool version = false;
  std::string input = "-";
  std::optional<std::string> output;
  std::string input_format = "auto";
  std::string output_format = "auto";
  std::size_t max_bytes = kDefaultMaxBytes;
  bool require_native = false;
};

struct ParseOutcome {
  CliOptions options;
  std::optional<disa_converter::CliResult> error;
};

std::optional<std::size_t> parse_size(std::string_view value) {
  if (value.empty()) return std::nullopt;
  std::size_t parsed = 0;
  for (char ch : value) {
    if (!std::isdigit(static_cast<unsigned char>(ch))) return std::nullopt;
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
  bool seen_require_native = false;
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
    } else if (arg == "--require-native") {
      if (duplicate(seen_require_native)) break;
      outcome.options.require_native = true;
    } else {
      outcome.error = disa_converter::argument_error_result("Unknown option: " + arg);
    }
  }
  if (!outcome.error && !outcome.options.help && !outcome.options.version && !outcome.options.convert) {
    outcome.error = disa_converter::argument_error_result("The convert command is required.");
  }
  return outcome;
}

disa_converter::CliResult write_artifacts(disa_converter::CliResult result, const CliOptions& options) {
  if (!result.ok || result.artifacts.empty() || !options.output || *options.output == "-") return result;
  for (const auto& artifact : result.artifacts) {
    (void)disa_converter_cli::safe_artifact_filename(artifact.filename);
  }

  const std::filesystem::path output_path(*options.output);
  std::error_code error;
  const bool use_directory = result.artifacts.size() > 1U ||
                             (std::filesystem::exists(output_path, error) &&
                              std::filesystem::is_directory(output_path, error));
  if (use_directory) {
    std::filesystem::create_directories(output_path, error);
    if (error) throw std::runtime_error("Unable to create output directory: " + output_path.string());
    for (const auto& artifact : result.artifacts) {
      const auto target = output_path / disa_converter_cli::safe_artifact_filename(artifact.filename);
      std::ofstream stream(target, std::ios::binary);
      if (!stream) throw std::runtime_error("Unable to open output file: " + target.string());
      stream << artifact.content;
      result.output_files.push_back(target.string());
    }
  } else {
    if (output_path.has_parent_path()) {
      std::filesystem::create_directories(output_path.parent_path(), error);
      if (error) throw std::runtime_error("Unable to create output parent: " + output_path.parent_path().string());
    }
    std::ofstream stream(output_path, std::ios::binary);
    if (!stream) throw std::runtime_error("Unable to open output file: " + output_path.string());
    stream << result.artifacts.front().content;
    result.output_files.push_back(output_path.string());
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
  std::vector<std::string> args;
  for (int index = 1; index < argc; ++index) args.emplace_back(argv[index]);
  const auto parsed = parse_args(args);
  if (parsed.error) return emit(*parsed.error, parsed.error->diagnostics.front().message);
  if (parsed.options.version) return emit(disa_converter::version_result(), "disa-converter");
  if (parsed.options.help) return emit(disa_converter::help_result(), "disa-converter convert --help");

  const auto input = disa_converter_cli::load_input_bounded({
      .command = "convert",
      .input = parsed.options.input,
      .input_format = parsed.options.input_format,
      .max_bytes = parsed.options.max_bytes,
  });
  if (!input.ok) {
    const auto error = input.argument_error ? disa_converter::argument_error_result(input.message)
                                            : disa_converter::io_error_result(input.message);
    return emit(error, input.message);
  }

  try {
    auto result = disa_converter::run_conversion({
        .input_name = parsed.options.input,
        .input_format = input.batch_format.value_or(parsed.options.input_format),
        .output_format = parsed.options.output_format,
        .batch_files = input.batch_files,
        .input_directory_name = input.directory_name,
        .source_bytes = input.source_bytes,
        .require_native = parsed.options.require_native,
    }, input.content);
    result = write_artifacts(std::move(result), parsed.options);
    return emit(result, result.ok ? "ok" : "conversion failed");
  } catch (const std::exception& error) {
    return emit(disa_converter::io_error_result(error.what()), error.what());
  }
}
