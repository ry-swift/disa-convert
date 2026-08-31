#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace disa_converter {

struct Diagnostic {
  std::string severity;
  std::string code;
  std::string message;
  std::string category;
};

struct ConversionMetrics {
  std::size_t source_bytes = 0;
  std::size_t symbol_count = 0;
  std::size_t footprint_count = 0;
  std::size_t pad_count = 0;
  std::size_t graphic_count = 0;
  bool native_complete = true;
};

struct Artifact {
  std::string filename;
  std::string format_id;
  std::string kind;
  std::string content;
};

struct BatchFile {
  std::string file_name;
  std::string source;
};

struct CliResult {
  std::string schema_version = "1.0";
  std::string command = "convert";
  bool ok = false;
  int exit_code = 1;
  std::string format_id;
  std::string kind;
  ConversionMetrics metrics;
  std::vector<Diagnostic> diagnostics;
  std::vector<Artifact> artifacts;
  std::vector<std::string> output_files;
};

std::string result_to_json(const CliResult& result);
CliResult argument_error_result(std::string_view message);
CliResult io_error_result(std::string_view message);
CliResult help_result();
CliResult version_result();

}  // namespace disa_converter
