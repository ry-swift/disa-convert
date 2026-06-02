cmake_minimum_required(VERSION 3.24)

project(kicad_interop_cpp
  VERSION 0.1.0
  DESCRIPTION "C++ core baseline for KiCad Web Interop"
  LANGUAGES CXX)

option(KICAD_INTEROP_CPP_BUILD_CLI "Build the native CLI baseline." ON)
option(KICAD_INTEROP_CPP_BUILD_TESTS "Build CTest/GoogleTest contract tests." ON)
option(KICAD_INTEROP_CPP_BUILD_WASM "Build the Emscripten embind baseline target." OFF)
option(KICAD_INTEROP_CPP_FETCH_GTEST "Fetch GoogleTest when it is not installed locally." OFF)

include(cmake/KicadInteropDependencies.cmake)

add_library(kicad_interop_cpp_core STATIC
  src/core_contract.cpp
  src/c_api.cpp)

target_compile_features(kicad_interop_cpp_core PUBLIC cxx_std_20)
target_include_directories(kicad_interop_cpp_core
  PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_compile_definitions(kicad_interop_cpp_core
  PUBLIC
    KICAD_INTEROP_CPP_VERSION="${PROJECT_VERSION}")

if(MSVC)
  target_compile_options(kicad_interop_cpp_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(kicad_interop_cpp_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_library(KicadInterop::CppCore ALIAS kicad_interop_cpp_core)

if(KICAD_INTEROP_CPP_BUILD_CLI)
  add_executable(kicad-interop-cpp cli/main.cpp)
  target_link_libraries(kicad-interop-cpp PRIVATE KicadInterop::CppCore)
endif()

if(KICAD_INTEROP_CPP_BUILD_WASM)
  if(NOT EMSCRIPTEN)
    message(FATAL_ERROR "KICAD_INTEROP_CPP_BUILD_WASM requires configuring with emcmake.")
  endif()
  add_executable(kicad_interop_cpp_wasm wasm/wasm_bridge.cpp)
  target_link_libraries(kicad_interop_cpp_wasm PRIVATE KicadInterop::CppCore)
  target_link_options(kicad_interop_cpp_wasm PRIVATE
    "-lembind"
    "-sMODULARIZE=1"
    "-sEXPORT_NAME=createKicadInteropCppModule")
endif()

if(KICAD_INTEROP_CPP_BUILD_TESTS)
  include(CTest)
  kicad_interop_configure_gtest()

  add_executable(kicad_interop_cpp_contract_tests tests/core_contract_test.cpp)
  target_link_libraries(kicad_interop_cpp_contract_tests PRIVATE KicadInterop::CppCore)

  if(TARGET GTest::gtest_main)
    target_link_libraries(kicad_interop_cpp_contract_tests PRIVATE GTest::gtest_main)
    target_compile_definitions(kicad_interop_cpp_contract_tests PRIVATE KICAD_INTEROP_CPP_HAS_GTEST=1)
    include(GoogleTest)
    gtest_discover_tests(kicad_interop_cpp_contract_tests)
  else()
    add_test(NAME kicad_interop_cpp_contract_tests COMMAND kicad_interop_cpp_contract_tests)
  endif()
endif()

