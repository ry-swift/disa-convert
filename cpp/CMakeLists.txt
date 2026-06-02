cmake_minimum_required(VERSION 3.24)

project(kicad_interop_cpp
  VERSION 0.1.0
  DESCRIPTION "C++ native CLI for KiCad Symbol PC export toolkit"
  LANGUAGES CXX)

option(KICAD_INTEROP_CPP_BUILD_CLI "Build the native CLI baseline." ON)
option(KICAD_INTEROP_CPP_BUILD_TESTS "Build CTest/GoogleTest contract tests." ON)
option(KICAD_INTEROP_CPP_BUILD_WASM "Build the Emscripten embind baseline target." OFF)
option(KICAD_INTEROP_CPP_FETCH_GTEST "Fetch GoogleTest when it is not installed locally." OFF)

include(cmake/KicadInteropDependencies.cmake)

add_library(kicad_interop_cpp_core STATIC
  src/sexpr_tokenizer.cpp
  src/sexpr_parser.cpp
  src/sexpr_printer.cpp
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
  add_executable(kicad-symbol-toolkit cli/main.cpp)
  target_link_libraries(kicad-symbol-toolkit PRIVATE KicadInterop::CppCore)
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

  add_executable(kicad_interop_cpp_sexpr_tests tests/sexpr_test.cpp)
  target_link_libraries(kicad_interop_cpp_sexpr_tests PRIVATE KicadInterop::CppCore)
  target_compile_definitions(kicad_interop_cpp_sexpr_tests
    PRIVATE
      KICAD_INTEROP_CPP_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")

  if(TARGET GTest::gtest_main)
    target_link_libraries(kicad_interop_cpp_contract_tests PRIVATE GTest::gtest_main)
    target_compile_definitions(kicad_interop_cpp_contract_tests PRIVATE KICAD_INTEROP_CPP_HAS_GTEST=1)
    target_link_libraries(kicad_interop_cpp_sexpr_tests PRIVATE GTest::gtest_main)
    target_compile_definitions(kicad_interop_cpp_sexpr_tests PRIVATE KICAD_INTEROP_CPP_HAS_GTEST=1)
    include(GoogleTest)
    gtest_discover_tests(kicad_interop_cpp_contract_tests)
    gtest_discover_tests(kicad_interop_cpp_sexpr_tests)
  else()
    add_test(NAME kicad_interop_cpp_contract_tests COMMAND kicad_interop_cpp_contract_tests)
    add_test(NAME kicad_interop_cpp_sexpr_tests COMMAND kicad_interop_cpp_sexpr_tests)
  endif()

  if(KICAD_INTEROP_CPP_BUILD_CLI)
    set(KICAD_INTEROP_SAMPLE_SYMBOL "${CMAKE_CURRENT_SOURCE_DIR}/../tlp250.kicad_sym")
    set(KICAD_INTEROP_SAMPLE_GSCH_4XXX "${CMAKE_CURRENT_SOURCE_DIR}/../4xxx")
    set(KICAD_INTEROP_SAMPLE_GSCH_74XGXX "${CMAKE_CURRENT_SOURCE_DIR}/../74xGxx")
    set(KICAD_INTEROP_SAMPLE_SCHEMATIC "${CMAKE_CURRENT_SOURCE_DIR}/../MY-STM32/MY-STM32.kicad_sch")
    set(KICAD_INTEROP_PHASE26_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/phase26-symbol-ir.json")
    set(KICAD_INTEROP_EXPECT_CLI_RESULT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectCliResult.cmake")

    add_test(NAME kicad_symbol_toolkit_version COMMAND kicad-symbol-toolkit --version)
    set_tests_properties(kicad_symbol_toolkit_version PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"exitCode\":0")

    add_test(NAME kicad_symbol_toolkit_help COMMAND kicad-symbol-toolkit --help)
    set_tests_properties(kicad_symbol_toolkit_help PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"exitCode\":0")

    add_test(NAME kicad_symbol_toolkit_bad_argument
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=exitCode.:2
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> --bad-option)

    add_test(NAME kicad_symbol_toolkit_missing_input
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=3
              -DKICAD_INTEROP_EXPECTED_STDOUT=exitCode.:3
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input does-not-exist.kicad_sym)

    add_test(NAME kicad_symbol_toolkit_inspect_symbol
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_SYMBOL}")
    set_tests_properties(kicad_symbol_toolkit_inspect_symbol PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"kicad-symbol-lib\"")

    add_test(NAME kicad_symbol_toolkit_inspect_gsch_4xxx
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_GSCH_4XXX}")
    set_tests_properties(kicad_symbol_toolkit_inspect_gsch_4xxx PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"gsch-symbol-lib\"")

    add_test(NAME kicad_symbol_toolkit_inspect_gsch_74xgxx
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_GSCH_74XGXX}")
    set_tests_properties(kicad_symbol_toolkit_inspect_gsch_74xgxx PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"gsch-symbol-lib\"")

    add_test(NAME kicad_symbol_toolkit_inspect_schematic
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_SCHEMATIC}")
    set_tests_properties(kicad_symbol_toolkit_inspect_schematic PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"kicad-schematic\"")

    add_test(NAME kicad_symbol_toolkit_write_artifact
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format symbol-ir-json --filename phase26 --output "${KICAD_INTEROP_PHASE26_OUTPUT}")
    set_tests_properties(kicad_symbol_toolkit_write_artifact PROPERTIES
      PASS_REGULAR_EXPRESSION "\"outputFiles\":\\[\".*phase26-symbol-ir\\.json\"\\]")
  endif()
endif()
