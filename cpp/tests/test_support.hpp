#pragma once

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

#ifndef KICAD_INTEROP_CPP_FIXTURE_ROOT
#define KICAD_INTEROP_CPP_FIXTURE_ROOT "."
#endif

namespace kicad_interop::test {

// 测试 helper 同时服务 GoogleTest 和无 GoogleTest 的离线 CTest fallback。断言统一抛异常，
// fallback main 再集中打印错误，避免每个测试文件维护一套略有差异的失败路径。
inline void require(bool condition, std::string_view message) {
  if (!condition) {
    throw std::runtime_error(std::string(message));
  }
}

inline std::string read_fixture(std::string_view relative) {
  const auto path = std::filesystem::path(KICAD_INTEROP_CPP_FIXTURE_ROOT) / std::string(relative);
  std::ifstream input(path, std::ios::binary);
  if (!input) {
    throw std::runtime_error("Unable to open fixture: " + path.string());
  }
  return std::string(std::istreambuf_iterator<char>(input), {});
}

template <typename... TestFunctions>
int run_fallback(TestFunctions... tests) {
  try {
    (tests(), ...);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
  return 0;
}

}  // namespace kicad_interop::test
