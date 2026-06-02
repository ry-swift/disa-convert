#include "kicad_interop/core_contract.hpp"

#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

struct CliOptions {
  std::string command = "inspect";
  std::string input = "-";
};

std::string read_stdin() {
  std::ostringstream buffer;
  buffer << std::cin.rdbuf();
  return buffer.str();
}

std::string read_file(const std::filesystem::path& path) {
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("Unable to open input file: " + path.string());
  }
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

std::string escape_json_string(const std::string& value) {
  std::ostringstream out;
  for (const char ch : value) {
    switch (ch) {
      case '\\':
        out << "\\\\";
        break;
      case '"':
        out << "\\\"";
        break;
      case '\n':
        out << "\\n";
        break;
      case '\r':
        out << "\\r";
        break;
      case '\t':
        out << "\\t";
        break;
      default:
        out << ch;
        break;
    }
  }
  return out.str();
}

CliOptions parse_args(const std::vector<std::string>& args) {
  CliOptions options;
  if (!args.empty() && !args[0].starts_with("--")) {
    options.command = args[0];
  }

  for (std::size_t index = 0; index < args.size(); ++index) {
    if (args[index] == "--input" && index + 1 < args.size()) {
      options.input = args[index + 1];
      ++index;
    }
  }
  return options;
}

std::string error_json(const std::string& message) {
  return "{\"schemaVersion\":\"cpp-core-v0\",\"command\":\"unknown\",\"ok\":false,\"exitCode\":3,"
         "\"diagnostics\":[{\"severity\":\"blocking\",\"code\":\"CPP_IO_ERROR\",\"category\":\"input\","
         "\"message\":\"" + escape_json_string(message) + "\"}]}";
}

}  // namespace

int main(int argc, char** argv) {
  try {
    std::vector<std::string> args;
    for (int index = 1; index < argc; ++index) {
      args.emplace_back(argv[index]);
    }
    const CliOptions options = parse_args(args);

    if (options.command != "inspect" && options.command != "validate") {
      std::cout << kicad_interop::unavailable_command_json(options.command) << '\n';
      return 1;
    }

    const std::string source = options.input == "-" ? read_stdin() : read_file(options.input);
    std::cout << kicad_interop::inspect_source_json(source, options.input) << '\n';
    return 0;
  } catch (const std::exception& error) {
    std::cout << error_json(error.what()) << '\n';
    std::cerr << error.what() << '\n';
    return 3;
  }
}
