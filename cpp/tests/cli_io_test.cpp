#include "../cli/io_helpers.hpp"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <streambuf>

namespace {

using disa_converter_cli::StreamReadStatus;

void require(bool condition, const std::string& message) {
  if (!condition) throw std::runtime_error(message);
}

class InterruptedReadBuffer : public std::streambuf {
 protected:
  std::streamsize xsgetn(char* target, std::streamsize count) override {
    if (reads_++ != 0) throw std::runtime_error("interrupted read");
    std::fill_n(target, count, 'x');
    return count;
  }

 private:
  int reads_ = 0;
};

class FailedWriteBuffer : public std::streambuf {
 public:
  explicit FailedWriteBuffer(bool fail_write) : fail_write_(fail_write) {}

 protected:
  std::streamsize xsputn(const char*, std::streamsize count) override {
    return fail_write_ ? count - 1 : count;
  }
  int sync() override { return -1; }

 private:
  bool fail_write_;
};

struct TemporaryDirectory {
  std::filesystem::path path = std::filesystem::temp_directory_path() /
      ("disa-cli-io-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  TemporaryDirectory() {
    require(std::filesystem::create_directory(path), "Unable to create unique IO test directory.");
  }
  ~TemporaryDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

void reads_actual_bytes_and_distinguishes_errors() {
  for (const auto size : {0U, 1U, 65535U, 65536U, 65537U}) {
    const std::string expected(size, 'x');
    std::istringstream stream(expected);
    std::string content;
    require(disa_converter_cli::read_stream_bounded(stream, content, size) == StreamReadStatus::Ok &&
                content == expected,
            "Exact input limit and EOF must succeed across chunk boundaries.");
  }
  std::istringstream too_large(std::string(65537U, 'x'));
  std::string content;
  require(disa_converter_cli::read_stream_bounded(too_large, content, 65536U) ==
              StreamReadStatus::LimitExceeded && content.size() == 65536U,
          "Actual bytes must enforce the limit without retaining overflow.");
  std::istringstream nonempty("x");
  content.clear();
  require(disa_converter_cli::read_stream_bounded(nonempty, content, 0U) ==
              StreamReadStatus::LimitExceeded,
          "A zero limit must reject a nonempty stream.");
  InterruptedReadBuffer buffer;
  std::istream interrupted(&buffer);
  content.clear();
  require(disa_converter_cli::read_stream_bounded(interrupted, content, 131072U) ==
              StreamReadStatus::ReadError && content.size() == 65536U,
          "A read interrupted after one full chunk must fail, not report EOF success.");
  std::istringstream failed("x");
  failed.setstate(std::ios::failbit);
  content.clear();
  require(disa_converter_cli::read_stream_bounded(failed, content, 10U) == StreamReadStatus::ReadError,
          "A failed stream without EOF must fail.");
  std::istringstream bad_eof;
  bad_eof.setstate(std::ios::badbit | std::ios::eofbit);
  require(disa_converter_cli::read_stream_bounded(bad_eof, content, 10U) == StreamReadStatus::ReadError,
          "A bad stream must fail even when EOF is also set.");
}

void detects_growth_after_size_precheck() {
  TemporaryDirectory directory;
  const auto path = directory.path / "growing.dsym";
  {
    std::ofstream stream(path, std::ios::binary);
    stream << "small";
  }
  const auto max_bytes = std::filesystem::file_size(path);
  {
    std::ofstream stream(path, std::ios::binary | std::ios::app);
    stream << "growth";
  }
  std::ifstream stream(path, std::ios::binary);
  std::string content;
  require(disa_converter_cli::read_stream_bounded(stream, content, static_cast<std::size_t>(max_bytes)) ==
              StreamReadStatus::LimitExceeded,
          "File growth after stat must be caught by the actual byte counter.");
}

void checks_write_and_flush_failures() {
  std::ostringstream valid;
  require(disa_converter_cli::write_stream_checked(valid, "output") && valid.str() == "output",
          "A normal stream must retain the complete output.");
  for (const bool fail_write : {true, false}) {
    FailedWriteBuffer buffer(fail_write);
    std::ostream stream(&buffer);
    require(!disa_converter_cli::write_stream_checked(stream, "output"),
            "Short writes and flush failures must both fail.");
  }
}

void rejects_all_input_aliases_before_writing() {
  TemporaryDirectory directory;
  const auto source = directory.path / "input.dsym";
  const auto second_source = directory.path / "second.dsym";
  {
    std::ofstream stream(source);
    stream << "source";
  }
  {
    std::ofstream stream(second_source);
    stream << "second";
  }
  const auto first_target = directory.path / "new.gsym";
  const auto alias = directory.path / "linked.gsym";
  std::filesystem::create_hard_link(second_source, alias);
  const auto rejected = [&](const std::filesystem::path& target) {
    try {
      disa_converter_cli::reject_input_aliases({source, second_source}, {first_target, target});
      return false;
    } catch (const std::runtime_error&) {
      return true;
    }
  };
  require(rejected(source) && rejected(alias) && !std::filesystem::exists(first_target),
          "Single paths and a later target aliasing any source must fail before writing.");
#ifdef _WIN32
  require(rejected(directory.path / "INPUT.DSYM"), "Windows case aliases must be rejected.");
  require(rejected(std::filesystem::path(source.native() + L"::$DATA")),
          "Windows default stream aliases must be rejected.");
  require(rejected(std::filesystem::path(source.native() + L":new-output")),
          "New Windows streams must not modify an input file.");
  require(rejected(std::filesystem::path(L"\\\\?\\" + source.native())),
          "Windows extended paths must preserve the drive qualifier when detecting streams.");
  const auto required = GetShortPathNameW(source.c_str(), nullptr, 0);
  std::wstring short_path(required, L'\0');
  const auto written = required == 0U ? 0U : GetShortPathNameW(source.c_str(), short_path.data(), required);
  if (written > 0U && written < required) {
    short_path.resize(written);
    const bool distinct = CompareStringOrdinal(source.c_str(), static_cast<int>(source.native().size()),
                                               short_path.c_str(), static_cast<int>(short_path.size()), TRUE) != CSTR_EQUAL;
    if (distinct) require(rejected(std::filesystem::path(short_path)), "Windows 8.3 aliases must be rejected.");
    else std::cerr << "Short path check skipped: no distinct 8.3 name.\n";
  } else {
    std::cerr << "Short path check skipped: error " << GetLastError() << '\n';
  }
#endif
  const auto symlink = directory.path / "symbolic.gsym";
  std::error_code error;
  std::filesystem::create_symlink(source, symlink, error);
#ifdef _WIN32
  if (error) {
    if (CreateSymbolicLinkW(symlink.c_str(), source.c_str(), 0x2U)) error.clear();
    else error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
  }
#endif
  if (!error) {
    require(rejected(symlink), "Symbolic links to an input must be rejected.");
  } else {
    std::cerr << "Symbolic link check skipped: error " << error.value() << '\n';
  }
  const auto existing_output = directory.path / "existing.gsym";
  {
    std::ofstream stream(existing_output);
    stream << "old output";
  }
  disa_converter_cli::reject_input_aliases({source, second_source}, {first_target, existing_output});
  std::ifstream stream(source);
  std::string preserved;
  std::getline(stream, preserved);
  require(preserved == "source", "Input alias checks must leave source files untouched.");
}

void utf8_paths_round_trip() {
  using disa_converter_cli::path_from_utf8;
  using disa_converter_cli::path_to_utf8;
  for (const std::string text : {"", "plain.dsym", u8"中文 目录/元件 \U0001F600.dsym"}) {
    require(path_to_utf8(path_from_utf8(text)) == text, "UTF-8 路径往返必须保持全部字节。");
  }
  TemporaryDirectory directory;
  const auto folder = directory.path / path_from_utf8(u8"中文 目录 \U0001F600");
  require(std::filesystem::create_directory(folder), "必须能创建 UTF-8 目录。");
  const auto source = folder / path_from_utf8(u8"元件 \U0001F600.dsym");
  {
    std::ofstream stream(source, std::ios::binary);
    stream << "utf8 path";
    require(static_cast<bool>(stream), "必须能写入 UTF-8 文件路径。");
  }
  std::ifstream stream(path_from_utf8(path_to_utf8(source)), std::ios::binary);
  std::string contents;
  std::getline(stream, contents);
  require(contents == "utf8 path", "路径往返后必须读取同一文件。");
}

}  // namespace

int main() {
  try {
    reads_actual_bytes_and_distinguishes_errors();
    detects_growth_after_size_precheck();
    checks_write_and_flush_failures();
    utf8_paths_round_trip();
    rejects_all_input_aliases_before_writing();
    return 0;
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
