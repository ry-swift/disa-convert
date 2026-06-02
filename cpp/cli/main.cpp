#include "kicad_interop/core_contract.hpp"
#include "input_loader.hpp"

#include <cctype>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr std::size_t kDefaultMaxBytes = 10U * 1024U * 1024U;

struct CliOptions {
  std::string command = "inspect";
  std::string input = "-";
  std::optional<std::string> output;
  std::string input_format = "auto";
  std::vector<std::string> formats;
  std::optional<std::string> filename;
  std::optional<std::string> compare_source;
  std::size_t max_bytes = kDefaultMaxBytes;
  int space = 2;
  bool help = false;
  bool version = false;
};

struct ParseOutcome {
  CliOptions options;
  bool has_error = false;
  kicad_interop::CliResult error;
};

bool is_command(std::string_view value) {
  return value == "inspect" || value == "validate" || value == "import" ||
         value == "export" || value == "convert";
}

bool is_option(std::string_view value) { return !value.empty() && value[0] == '-'; }

void split_formats(std::string_view value, std::vector<std::string>& formats) {
  std::string current;
  for (const char ch : value) {
    if (ch == ',') {
      if (!current.empty()) {
        formats.push_back(current);
        current.clear();
      }
    } else {
      current.push_back(ch);
    }
  }
  if (!current.empty()) {
    formats.push_back(current);
  }
}

std::optional<std::size_t> parse_size(std::string_view value) {
  if (value.empty()) return std::nullopt;
  std::uint64_t parsed = 0;
  for (const char ch : value) {
    if (!std::isdigit(static_cast<unsigned char>(ch))) {
      return std::nullopt;
    }
    parsed = parsed * 10U + static_cast<unsigned>(ch - '0');
    if (parsed > static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max())) {
      return std::nullopt;
    }
  }
  return static_cast<std::size_t>(parsed);
}

ParseOutcome parse_args(const std::vector<std::string>& args) {
  ParseOutcome outcome;
  std::size_t index = 0;
  if (!args.empty() && !is_option(args[0])) {
    if (!is_command(args[0])) {
      outcome.has_error = true;
      outcome.error = kicad_interop::argument_error_result("unknown", "Unknown command: " + args[0]);
      return outcome;
    }
    outcome.options.command = args[0];
    index = 1;
  }

  auto require_value = [&](std::size_t current, std::string_view option) -> std::optional<std::string> {
    if (current + 1 >= args.size() || is_option(args[current + 1])) {
      outcome.has_error = true;
      outcome.error = kicad_interop::argument_error_result(outcome.options.command,
                                                           "Missing value for " + std::string(option));
      return std::nullopt;
    }
    return args[current + 1];
  };
  auto reject_duplicate = [&](bool seen, std::string_view option) -> bool {
    if (!seen) {
      return false;
    }
    outcome.has_error = true;
    outcome.error = kicad_interop::argument_error_result(outcome.options.command,
                                                         "Duplicate option: " + std::string(option));
    return true;
  };

  bool seen_input = false;
  bool seen_output = false;
  bool seen_input_format = false;
  bool seen_filename = false;
  bool seen_max_bytes = false;
  bool seen_space = false;
  bool seen_compare_source = false;

  for (; index < args.size() && !outcome.has_error; ++index) {
    const std::string& arg = args[index];
    if (arg == "--help") {
      outcome.options.help = true;
    } else if (arg == "--version") {
      outcome.options.version = true;
    } else if (arg == "--compare-source") {
      if (reject_duplicate(seen_compare_source, arg)) break;
      seen_compare_source = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      outcome.options.compare_source = *value;
      ++index;
    } else if (arg == "--input" || arg == "-i") {
      if (reject_duplicate(seen_input, arg)) break;
      seen_input = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      outcome.options.input = *value;
      ++index;
    } else if (arg == "--output" || arg == "-o") {
      if (reject_duplicate(seen_output, arg)) break;
      seen_output = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      outcome.options.output = *value;
      ++index;
    } else if (arg == "--input-format") {
      if (reject_duplicate(seen_input_format, arg)) break;
      seen_input_format = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      outcome.options.input_format = *value;
      ++index;
    } else if (arg == "--format" || arg == "-f") {
      const auto value = require_value(index, arg);
      if (!value) break;
      split_formats(*value, outcome.options.formats);
      ++index;
    } else if (arg == "--filename") {
      if (reject_duplicate(seen_filename, arg)) break;
      seen_filename = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      outcome.options.filename = *value;
      ++index;
    } else if (arg == "--max-bytes") {
      if (reject_duplicate(seen_max_bytes, arg)) break;
      seen_max_bytes = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      const auto parsed = parse_size(*value);
      if (!parsed) {
        outcome.has_error = true;
        outcome.error = kicad_interop::argument_error_result(outcome.options.command,
                                                             "--max-bytes must be a non-negative integer");
        break;
      }
      outcome.options.max_bytes = *parsed;
      ++index;
    } else if (arg == "--space") {
      if (reject_duplicate(seen_space, arg)) break;
      seen_space = true;
      const auto value = require_value(index, arg);
      if (!value) break;
      const auto parsed = parse_size(*value);
      if (!parsed) {
        outcome.has_error = true;
        outcome.error = kicad_interop::argument_error_result(outcome.options.command,
                                                             "--space must be a non-negative integer");
        break;
      }
      outcome.options.space = static_cast<int>(*parsed);
      ++index;
    } else {
      outcome.has_error = true;
      outcome.error = kicad_interop::argument_error_result(outcome.options.command,
                                                           "Unknown option or positional argument: " + arg);
    }
  }
  return outcome;
}

std::string artifact_extension(std::string_view format_id) {
  if (format_id == "symbol-ir-json") return ".symbol-ir.json";
  if (format_id == "schematic-ir-json") return ".schematic-ir.json";
  return ".json";
}

std::string safe_filename(std::string candidate) {
  if (candidate.empty()) candidate = "artifact";
  if (candidate == "." || candidate == ".." || candidate.find('/') != std::string::npos ||
      candidate.find('\\') != std::string::npos || candidate.find(':') != std::string::npos) {
    throw std::runtime_error("Unsafe --filename value: " + candidate);
  }
  return candidate;
}

bool supports_phase26_artifact(std::string_view kind, std::string_view format_id) {
  return (kind == "symbol-library" && format_id == "symbol-ir-json") ||
         (kind == "schematic" && format_id == "schematic-ir-json");
}

std::string metadata_document_json(const CliOptions& options, const kicad_interop::CliResult& inspected) {
  std::ostringstream out;
  out << "{\"phase\":\"26\",\"command\":\"" << options.command << "\",\"inputFormat\":\""
      << options.input_format << "\",\"sourceBytes\":" << inspected.metrics.source_bytes << "}";
  return out.str();
}

kicad_interop::Artifact metadata_artifact(const CliOptions& options, const kicad_interop::CliResult& inspected,
                                          std::string_view format_id) {
  kicad_interop::Artifact artifact;
  artifact.format_id = std::string(format_id);
  artifact.kind = inspected.kind;
  artifact.filename = safe_filename(options.filename.value_or("artifact")) + artifact_extension(format_id);
  artifact.content = "{\"schemaVersion\":\"1.0\",\"phase\":\"26\",\"semanticStatus\":\"scaffold-only\","
                     "\"formatId\":\"" + artifact.format_id + "\",\"kind\":\"" + artifact.kind +
                     "\",\"sourceBytes\":" + std::to_string(inspected.metrics.source_bytes) + "}";
  return artifact;
}

kicad_interop::CliResult write_artifacts(kicad_interop::CliResult result, const CliOptions& options) {
  if (!result.ok || result.artifacts.empty() || !options.output || *options.output == "-") {
    return result;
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
      const auto target = output_path / safe_filename(artifact.filename);
      std::ofstream output(target, std::ios::binary);
      if (!output) throw std::runtime_error("Unable to open output file: " + target.string());
      output << artifact.content;
      result.output_files.push_back(target.string());
    }
  } else {
    if (output_path.has_parent_path()) {
      std::filesystem::create_directories(output_path.parent_path(), error);
      if (error) throw std::runtime_error("Unable to create output parent: " + output_path.parent_path().string());
    }
    std::ofstream output(output_path, std::ios::binary);
    if (!output) throw std::runtime_error("Unable to open output file: " + output_path.string());
    output << result.artifacts.front().content;
    result.output_files.push_back(output_path.string());
  }
  return result;
}

kicad_interop::CliResult run_command(const CliOptions& options, const kicad_interop_cli::LoadedInput& input) {
  auto load_compare_source = [&]() -> std::optional<std::string> {
    if (!options.compare_source) return std::nullopt;
    const auto compare = kicad_interop_cli::load_input_bounded({
        .command = "compare-source", .input = *options.compare_source,
        .input_format = "kicad-symbol-lib", .max_bytes = options.max_bytes});
    if (!compare.ok) throw std::runtime_error(compare.message);
    return compare.content;
  };

  if (!input.batch_files.empty()) {
    const kicad_interop::SymbolCommandRequest request{
        .command = options.command, .input = options.input, .input_format = input.batch_format.value_or(options.input_format),
        .formats = options.formats, .filename = options.filename, .compare_source = load_compare_source(),
        .compare_source_name = options.compare_source.value_or(""), .batch_files = input.batch_files,
        .input_directory_name = input.directory_name, .source_bytes = input.source_bytes, .space = options.space};
    return write_artifacts(kicad_interop::run_symbol_command(request, {}), options);
  }

  auto inspected = kicad_interop::inspect_source(input.content, options.input);
  inspected.command = options.command;
  if (!inspected.ok) {
    return inspected;
  }
  if (options.command == "inspect" || options.command == "validate") {
    return inspected;
  }
  if (inspected.kind == "symbol-library") {
    const kicad_interop::SymbolCommandRequest request{
        .command = options.command, .input = options.input, .input_format = options.input_format,
        .formats = options.formats, .filename = options.filename, .compare_source = load_compare_source(),
        .compare_source_name = options.compare_source.value_or(""), .source_bytes = input.source_bytes,
        .space = options.space};
    return write_artifacts(kicad_interop::run_symbol_command(request, input.content), options);
  }
  if (inspected.kind == "schematic") {
    const kicad_interop::SchematicCommandRequest request{
        .command = options.command, .input = options.input, .input_format = options.input_format,
        .formats = options.formats, .filename = options.filename,
        .compare_source_requested = options.compare_source.has_value(),
        .compare_source_name = options.compare_source.value_or(""), .source_bytes = input.source_bytes,
        .space = options.space};
    return write_artifacts(kicad_interop::run_schematic_command(request, input.content), options);
  }
  if (options.command == "import") {
    inspected.document_json = metadata_document_json(options, inspected);
    return inspected;
  }
  if (options.formats.empty()) {
    return kicad_interop::argument_error_result(options.command, "--format is required for export and convert");
  }

  kicad_interop::CliResult result = inspected;
  result.format_id = options.formats.front();
  result.document_json = metadata_document_json(options, inspected);
  for (const std::string& format_id : options.formats) {
    if (!supports_phase26_artifact(inspected.kind, format_id)) {
      return kicad_interop::unavailable_command_result(options.command);
    }
    result.artifacts.push_back(metadata_artifact(options, inspected, format_id));
  }
  return write_artifacts(result, options);
}

int emit(const kicad_interop::CliResult& result, std::string_view summary = {}) {
  std::cout << kicad_interop::result_to_json(result) << '\n';
  if (!summary.empty()) std::cerr << summary << '\n';
  return result.exit_code;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> args;
  for (int index = 1; index < argc; ++index) {
    args.emplace_back(argv[index]);
  }

  const ParseOutcome parsed = parse_args(args);
  if (parsed.has_error) {
    return emit(parsed.error, parsed.error.diagnostics.front().message);
  }
  const CliOptions& options = parsed.options;
  if (options.version) {
    return emit(kicad_interop::version_result(), "kicad-symbol-toolkit " KICAD_INTEROP_CPP_VERSION);
  }
  if (options.help) {
    return emit(kicad_interop::help_result(options.command), "Usage: kicad-symbol-toolkit <command> [options]");
  }

  const auto input = kicad_interop_cli::load_input_bounded({
      .command = options.command, .input = options.input, .input_format = options.input_format,
      .max_bytes = options.max_bytes});
  if (!input.ok) {
    const auto result = input.argument_error
                          ? kicad_interop::argument_error_result(options.command, input.message)
                          : kicad_interop::io_error_result(options.command, input.message);
    return emit(result, input.message);
  }

  try {
    const auto result = run_command(options, input);
    return emit(result, result.ok ? "ok" : "command failed");
  } catch (const std::exception& error) {
    return emit(kicad_interop::io_error_result(options.command, error.what()), error.what());
  }
}
