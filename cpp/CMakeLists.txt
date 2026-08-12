cmake_minimum_required(VERSION 3.24)

project(kicad_interop_cpp
  VERSION 0.1.0
  DESCRIPTION "C++ native CLI for KiCad Symbol PC export toolkit"
  LANGUAGES CXX)

option(KICAD_INTEROP_CPP_BUILD_CLI "Build the native CLI baseline." ON)
option(KICAD_INTEROP_CPP_BUILD_TESTS "Build CTest/GoogleTest contract tests." ON)
option(KICAD_INTEROP_CPP_FETCH_GTEST "Fetch GoogleTest when it is not installed locally." OFF)
option(KICAD_INTEROP_CPP_WARNINGS_AS_ERRORS "Treat project C++ compiler warnings as errors." OFF)
option(KICAD_INTEROP_CPP_ENABLE_CLANG_TIDY "Run clang-tidy for project C++ targets during builds." OFF)
option(BUILD_SHARED_LIBS "Build shared libraries." OFF)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(KICAD_INTEROP_CPP_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(KICAD_INTEROP_CPP_OS "linux")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(KICAD_INTEROP_CPP_OS "macos")
else()
  message(FATAL_ERROR "Unsupported target operating system: ${CMAKE_SYSTEM_NAME}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows" AND CMAKE_GENERATOR_PLATFORM)
  string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" KICAD_INTEROP_CPP_PROCESSOR)
else()
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" KICAD_INTEROP_CPP_PROCESSOR)
endif()
if(KICAD_INTEROP_CPP_PROCESSOR MATCHES "^(x64|x86_64|amd64)$")
  set(KICAD_INTEROP_CPP_ARCH "x86_64")
elseif(KICAD_INTEROP_CPP_PROCESSOR MATCHES "^(arm64|aarch64)$")
  set(KICAD_INTEROP_CPP_ARCH "arm64")
else()
  message(FATAL_ERROR "Unsupported target architecture: ${KICAD_INTEROP_CPP_PROCESSOR}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang)$")
  if(KICAD_INTEROP_CPP_ARCH STREQUAL "x86_64")
    set(KICAD_INTEROP_CPP_ARCH_COMPILE_OPTIONS -march=x86-64 -mtune=generic)
  else()
    set(KICAD_INTEROP_CPP_ARCH_COMPILE_OPTIONS -march=armv8-a)
  endif()
endif()

# 这些开关只作用于当前 C++ CLI 子树：默认构建保持 warning 只告警，PC 交付
# 或 CI 需要收紧门禁时再显式打开，避免把本地编辑器清理工作变成构建阻断。
if(KICAD_INTEROP_CPP_ENABLE_CLANG_TIDY)
  find_program(KICAD_INTEROP_CPP_CLANG_TIDY_EXE NAMES clang-tidy)
  if(NOT KICAD_INTEROP_CPP_CLANG_TIDY_EXE)
    message(FATAL_ERROR
      "KICAD_INTEROP_CPP_ENABLE_CLANG_TIDY=ON requires clang-tidy in PATH. "
      "Install clang-tidy or configure with KICAD_INTEROP_CPP_ENABLE_CLANG_TIDY=OFF.")
  endif()
  set(CMAKE_CXX_CLANG_TIDY "${KICAD_INTEROP_CPP_CLANG_TIDY_EXE}")
endif()

function(kicad_interop_configure_target_warnings target_name)
  # 所有手写 target 共享同一套 warning 基线，避免 core、CLI 和测试之间出现
  # “某处提示未使用代码、某处完全静默”的维护差异；是否升级为 error 由显式
  # KICAD_INTEROP_CPP_WARNINGS_AS_ERRORS 开关控制。
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /permissive-)
    if(KICAD_INTEROP_CPP_WARNINGS_AS_ERRORS)
      target_compile_options(${target_name} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    if(KICAD_INTEROP_CPP_WARNINGS_AS_ERRORS)
      target_compile_options(${target_name} PRIVATE -Werror)
    endif()
  endif()
  if(KICAD_INTEROP_CPP_ARCH_COMPILE_OPTIONS)
    target_compile_options(${target_name} PRIVATE ${KICAD_INTEROP_CPP_ARCH_COMPILE_OPTIONS})
  endif()
endfunction()

include(cmake/KicadInteropDependencies.cmake)
kicad_interop_configure_production_deps()

add_library(kicad_interop_cpp_core STATIC
  src/formats.cpp
  src/sexpr_tokenizer.cpp
  src/sexpr_parser.cpp
  src/sexpr_printer.cpp
  src/symbol_parser.cpp
  src/symbol_ir.cpp
  src/schematic_parser.cpp
  src/schematic_ir.cpp
  src/schematic_json.cpp
  src/schematic_exporter.cpp
  src/symbol_json.cpp
  src/symbol_exporter.cpp
  src/symbol_diff.cpp
  src/footprint_ir.cpp
  src/footprint_json.cpp
  src/footprint_kicad.cpp
  src/disa_footprint_json.cpp
  src/disa_footprint_xml.cpp
  src/disa_symbol_common.cpp
  src/footprint_exporter.cpp
  src/footprint_command.cpp
  src/lossless_symbol.cpp
  src/gsch_symbol.cpp
  src/disa_json.cpp
  src/disa_xml.cpp
  src/disa_symbol_package.cpp
  src/command_pipeline.cpp
  src/symbol_command.cpp
  src/schematic_command.cpp
  src/core_contract.cpp)

target_compile_features(kicad_interop_cpp_core PUBLIC cxx_std_20)
target_include_directories(kicad_interop_cpp_core
  PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_compile_definitions(kicad_interop_cpp_core
  PUBLIC
    KICAD_INTEROP_CPP_VERSION="${PROJECT_VERSION}"
  PRIVATE
    KICAD_INTEROP_CPP_OS="${KICAD_INTEROP_CPP_OS}"
    KICAD_INTEROP_CPP_ARCH="${KICAD_INTEROP_CPP_ARCH}")
target_link_libraries(kicad_interop_cpp_core
  PRIVATE
    nlohmann_json::nlohmann_json
    ${KICAD_INTEROP_CPP_PUGIXML_TARGET})
kicad_interop_configure_target_warnings(kicad_interop_cpp_core)

add_library(KicadInterop::CppCore ALIAS kicad_interop_cpp_core)

if(KICAD_INTEROP_CPP_BUILD_CLI)
  add_executable(kicad-symbol-toolkit
    cli/artifact_filename.cpp
    cli/input_loader.cpp
    cli/main.cpp)
  target_link_libraries(kicad-symbol-toolkit PRIVATE KicadInterop::CppCore)
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_link_options(kicad-symbol-toolkit PRIVATE -static-libstdc++ -static-libgcc)
  endif()
  kicad_interop_configure_target_warnings(kicad-symbol-toolkit)
endif()

if(KICAD_INTEROP_CPP_BUILD_TESTS)
  include(CTest)
  kicad_interop_configure_gtest()

  set(KICAD_INTEROP_CPP_TEST_TARGETS)

  function(kicad_interop_add_cpp_test test_target test_source)
    # 单个测试 target 的构造规则集中在这里：所有测试都链接 core、继承 warning 基线；需要外部
    # fixture 的测试显式声明 USES_FIXTURES，避免复制粘贴时遗漏 fixture root define。
    cmake_parse_arguments(KICAD_INTEROP_TEST "USES_FIXTURES" "" "" ${ARGN})
    add_executable(${test_target} ${test_source})
    target_link_libraries(${test_target} PRIVATE KicadInterop::CppCore)
    if(KICAD_INTEROP_TEST_USES_FIXTURES)
      target_compile_definitions(${test_target}
        PRIVATE
          KICAD_INTEROP_CPP_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
    endif()
    kicad_interop_configure_target_warnings(${test_target})
    list(APPEND KICAD_INTEROP_CPP_TEST_TARGETS ${test_target})
    set(KICAD_INTEROP_CPP_TEST_TARGETS "${KICAD_INTEROP_CPP_TEST_TARGETS}" PARENT_SCOPE)
  endfunction()

  kicad_interop_add_cpp_test(kicad_interop_cpp_contract_tests tests/core_contract_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_format_registry_tests tests/format_registry_test.cpp)
  kicad_interop_add_cpp_test(kicad_interop_cpp_command_pipeline_tests tests/command_pipeline_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_sexpr_tests tests/sexpr_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_symbol_tests tests/symbol_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_schematic_tests tests/schematic_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_schematic_export_tests tests/schematic_export_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_schematic_command_tests tests/schematic_command_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_symbol_export_tests tests/symbol_export_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_disa_symbol_tests tests/disa_symbol_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_disa_symbol_lossless_tests tests/disa_symbol_lossless_test.cpp
                             USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_symbol_diff_tests tests/symbol_diff_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_disa_batch_tests tests/disa_batch_test.cpp USES_FIXTURES)
  kicad_interop_add_cpp_test(kicad_interop_cpp_footprint_tests tests/footprint_test.cpp USES_FIXTURES)

  if(TARGET GTest::gtest_main)
    include(GoogleTest)
  endif()
  foreach(test_target IN LISTS KICAD_INTEROP_CPP_TEST_TARGETS)
    if(TARGET GTest::gtest_main)
      target_link_libraries(${test_target} PRIVATE GTest::gtest_main)
      target_compile_definitions(${test_target} PRIVATE KICAD_INTEROP_CPP_HAS_GTEST=1)
      gtest_discover_tests(${test_target})
    else()
      add_test(NAME ${test_target} COMMAND ${test_target})
    endif()
  endforeach()

  if(KICAD_INTEROP_CPP_BUILD_CLI)
    set(KICAD_INTEROP_SAMPLE_SYMBOL "${CMAKE_CURRENT_SOURCE_DIR}/../tlp250.kicad_sym")
    set(KICAD_INTEROP_SAMPLE_GSCH_4XXX "${CMAKE_CURRENT_SOURCE_DIR}/../4xxx")
    set(KICAD_INTEROP_SAMPLE_GSCH_74XGXX "${CMAKE_CURRENT_SOURCE_DIR}/../74xGxx")
    set(KICAD_INTEROP_SAMPLE_DISA_JSON "${CMAKE_CURRENT_SOURCE_DIR}/../video_schlib_VCC.json.dsym")
    set(KICAD_INTEROP_SAMPLE_DISA_XML "${CMAKE_CURRENT_SOURCE_DIR}/../video_schlib_VCC.xml.dsym")
    set(KICAD_INTEROP_SAMPLE_DFOO_JSON "${CMAKE_CURRENT_SOURCE_DIR}/../BUSPCI.json.dfoo")
    set(KICAD_INTEROP_SAMPLE_DFOO_XML "${CMAKE_CURRENT_SOURCE_DIR}/../BUSPCI.xml.dfoo")
    set(KICAD_INTEROP_SAMPLE_SCHEMATIC "${CMAKE_CURRENT_SOURCE_DIR}/../MY-STM32/MY-STM32.kicad_sch")
    set(KICAD_INTEROP_COMPARE_DIFFERENT "${CMAKE_CURRENT_BINARY_DIR}/phase28-semantic-different.kicad_sym")
    set(KICAD_INTEROP_BAD_SCHEMATIC "${CMAKE_CURRENT_BINARY_DIR}/phase29-bad.kicad_sch")
    set(KICAD_INTEROP_STDIN_SYMBOL "${CMAKE_CURRENT_BINARY_DIR}/stdin-symbol.kicad_sym")
    set(KICAD_INTEROP_PHASE29_NATIVE_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/phase29-MY-STM32.kicad_sch")
    set(KICAD_INTEROP_PHASE29_COMPARE_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/phase29-compare-unsupported.kicad_sch")
    set(KICAD_INTEROP_FOOTPRINT_NATIVE_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUSPCI.kicad_mod")
    set(KICAD_INTEROP_FOOTPRINT_GFTP_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUSPCI.gftp")
    set(KICAD_INTEROP_FOOTPRINT_AUTO_GFTP_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUSPCI-auto.gftp")
    set(KICAD_INTEROP_FOOTPRINT_XML_GFTP_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUSPCI-xml.gftp")
    set(KICAD_INTEROP_FOOTPRINT_WRONG_KIND_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BUSPCI.gsym")
    set(KICAD_INTEROP_FOOTPRINT_CROSS_KIND_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tlp250.kicad_mod")
    set(KICAD_INTEROP_PHASE26_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/phase26-symbol-ir.json")
    set(KICAD_INTEROP_EXPECT_CLI_RESULT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectCliResult.cmake")
    set(KICAD_INTEROP_DISA_JSON_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase28-disa-json-dir")
    set(KICAD_INTEROP_DISA_XML_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase28-disa-xml-dir")
    set(KICAD_INTEROP_DISA_MIXED_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase28-disa-mixed-dir")
    set(KICAD_INTEROP_DISA_EMPTY_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase28-disa-empty-dir")
    set(KICAD_INTEROP_DISA_DOUBLE_JSON_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase30-disa-double-json-dir")
    set(KICAD_INTEROP_DFOO_JSON_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase32-dfoo-json-dir")
    set(KICAD_INTEROP_DFOO_XML_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase32-dfoo-xml-dir")
    set(KICAD_INTEROP_DFOO_MIXED_DIR "${CMAKE_CURRENT_BINARY_DIR}/phase32-dfoo-mixed-dir")
    file(SIZE "${KICAD_INTEROP_SAMPLE_DISA_JSON}" KICAD_INTEROP_SAMPLE_DISA_JSON_SIZE)
    math(EXPR KICAD_INTEROP_DISA_TOTAL_LIMIT "${KICAD_INTEROP_SAMPLE_DISA_JSON_SIZE} + 1")
    file(MAKE_DIRECTORY "${KICAD_INTEROP_DISA_JSON_DIR}" "${KICAD_INTEROP_DISA_XML_DIR}"
                        "${KICAD_INTEROP_DISA_MIXED_DIR}" "${KICAD_INTEROP_DISA_EMPTY_DIR}"
                        "${KICAD_INTEROP_DISA_DOUBLE_JSON_DIR}"
                        "${KICAD_INTEROP_DFOO_JSON_DIR}" "${KICAD_INTEROP_DFOO_XML_DIR}"
                        "${KICAD_INTEROP_DFOO_MIXED_DIR}")
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_JSON}" "${KICAD_INTEROP_DISA_JSON_DIR}/video_schlib_VCC.json.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_XML}" "${KICAD_INTEROP_DISA_XML_DIR}/video_schlib_VCC.xml.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_JSON}" "${KICAD_INTEROP_DISA_MIXED_DIR}/video_schlib_VCC.json.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_XML}" "${KICAD_INTEROP_DISA_MIXED_DIR}/video_schlib_VCC.xml.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_JSON}" "${KICAD_INTEROP_DISA_DOUBLE_JSON_DIR}/a.json.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DISA_JSON}" "${KICAD_INTEROP_DISA_DOUBLE_JSON_DIR}/b.json.dsym" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DFOO_JSON}" "${KICAD_INTEROP_DFOO_JSON_DIR}/BUSPCI.json.dfoo" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DFOO_XML}" "${KICAD_INTEROP_DFOO_XML_DIR}/BUSPCI.xml.dfoo" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DFOO_JSON}" "${KICAD_INTEROP_DFOO_MIXED_DIR}/BUSPCI.json.dfoo" COPYONLY)
    configure_file("${KICAD_INTEROP_SAMPLE_DFOO_XML}" "${KICAD_INTEROP_DFOO_MIXED_DIR}/BUSPCI.xml.dfoo" COPYONLY)
    file(WRITE "${KICAD_INTEROP_COMPARE_DIFFERENT}"
      "(kicad_symbol_lib\n"
      "  (version 20251024)\n"
      "  (generator \"semantic_diff_fixture\")\n"
      "  (symbol \"DIFFERENT\"\n"
      "    (property \"Reference\" \"U\")\n"
      "  )\n"
      ")\n")
    file(WRITE "${KICAD_INTEROP_BAD_SCHEMATIC}" "(kicad_sch (version 20250101)\n")
    file(WRITE "${KICAD_INTEROP_STDIN_SYMBOL}" "(kicad_symbol_lib (version 20251024))")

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

    add_test(NAME kicad_symbol_toolkit_input_format_mismatch_symbol
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=CLI_ARGUMENT_ERROR
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --input-format gsch-symbol-lib)

    add_test(NAME kicad_symbol_toolkit_input_format_mismatch_disa
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=CLI_ARGUMENT_ERROR
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_SAMPLE_DISA_JSON}"
              --input-format disa-xml-dsym)

    add_test(NAME kicad_symbol_toolkit_space_limit
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=space.must.be.an.integer.between.0.and.8
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --space 9999999999)

    add_test(NAME kicad_symbol_toolkit_explicit_stdin
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=formatId.:.kicad-symbol-lib
              -DKICAD_INTEROP_STDIN_FILE="${KICAD_INTEROP_STDIN_SYMBOL}"
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input -)

    add_test(NAME kicad_symbol_toolkit_missing_input_value
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=Missing.value.for.--input
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input)

    add_test(NAME kicad_symbol_toolkit_space_overflow
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=space.must.be.an.integer.between.0.and.8
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --space 18446744073709551616)

    add_test(NAME kicad_symbol_toolkit_max_bytes_overflow
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=max-bytes.must.be.a.non-negative.integer
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --max-bytes 18446744073709551616)

    add_test(NAME kicad_symbol_toolkit_unsafe_filename
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=reserved.Windows.device.name
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format symbol-ir-json --filename CON)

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

    add_test(NAME kicad_symbol_toolkit_inspect_dfoo_json
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_DFOO_JSON}")
    set_tests_properties(kicad_symbol_toolkit_inspect_dfoo_json PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"disa-json-dfoo\".*\"footprintPadCount\":120")

    add_test(NAME kicad_symbol_toolkit_inspect_dfoo_xml
      COMMAND kicad-symbol-toolkit inspect --input "${KICAD_INTEROP_SAMPLE_DFOO_XML}")
    set_tests_properties(kicad_symbol_toolkit_inspect_dfoo_xml PROPERTIES
      PASS_REGULAR_EXPRESSION "\"schemaVersion\":\"1\\.0\".*\"formatId\":\"disa-xml-dfoo\".*\"footprintPadCount\":120")

    add_test(NAME kicad_symbol_toolkit_convert_schematic_json
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SCHEMATIC}"
              --format schematic-ir-json --filename MY-STM32)
    set_tests_properties(kicad_symbol_toolkit_convert_schematic_json PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"kicad-schematic\".*\"formatId\":\"schematic-ir-json\"")

    add_test(NAME kicad_symbol_toolkit_convert_schematic_native
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_PHASE29_NATIVE_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=outputFiles.:\\[\".*phase29-MY-STM32\\.kicad_sch\"\\]
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SCHEMATIC}"
              --format kicad-schematic --output "${KICAD_INTEROP_PHASE29_NATIVE_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_json_to_kicad_footprint
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_NATIVE_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_PRESENT="${KICAD_INTEROP_FOOTPRINT_NATIVE_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_NONEMPTY="${KICAD_INTEROP_FOOTPRINT_NATIVE_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=outputFiles.:\\[\".*BUSPCI\\.kicad_mod\"\\]
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_DFOO_JSON}"
              --input-format disa-json-dfoo --format kicad-footprint --output "${KICAD_INTEROP_FOOTPRINT_NATIVE_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_json_to_gftp_footprint
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_PRESENT="${KICAD_INTEROP_FOOTPRINT_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_NONEMPTY="${KICAD_INTEROP_FOOTPRINT_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=outputFiles.:\\[\".*BUSPCI\\.gftp\"\\]
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_DFOO_JSON}"
              --input-format disa-json-dfoo --format gftp-footprint --output "${KICAD_INTEROP_FOOTPRINT_GFTP_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_json_auto_to_gftp_footprint
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_AUTO_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_PRESENT="${KICAD_INTEROP_FOOTPRINT_AUTO_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_NONEMPTY="${KICAD_INTEROP_FOOTPRINT_AUTO_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=outputFiles.:\\[\".*BUSPCI-auto\\.gftp\"\\]
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_DFOO_JSON}"
              --input-format auto --format auto --output "${KICAD_INTEROP_FOOTPRINT_AUTO_GFTP_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_xml_to_gftp_footprint
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_XML_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_PRESENT="${KICAD_INTEROP_FOOTPRINT_XML_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_NONEMPTY="${KICAD_INTEROP_FOOTPRINT_XML_GFTP_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=outputFiles.:\\[\".*BUSPCI-xml\\.gftp\"\\]
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_DFOO_XML}"
              --input-format disa-xml-dfoo --format gftp-footprint --output "${KICAD_INTEROP_FOOTPRINT_XML_GFTP_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_xml_to_ir
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_DFOO_XML}"
              --input-format disa-xml-dfoo --format footprint-ir-json --filename BUSPCI)
    set_tests_properties(kicad_symbol_toolkit_convert_dfoo_xml_to_ir PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-xml-dfoo\".*\"formatId\":\"footprint-ir-json\"")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_to_gsch_symbol_blocked
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_WRONG_KIND_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_ABSENT="${KICAD_INTEROP_FOOTPRINT_WRONG_KIND_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=1
              -DKICAD_INTEROP_EXPECTED_STDOUT=UNSUPPORTED_FOOTPRINT_EXPORT
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_DFOO_XML}"
              --input-format disa-xml-dfoo --format gsch-symbol-lib --output "${KICAD_INTEROP_FOOTPRINT_WRONG_KIND_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_json_dir_to_kicad_footprint
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_DFOO_JSON_DIR}"
              --input-format disa-json-dfoo --format kicad-footprint)
    set_tests_properties(kicad_symbol_toolkit_convert_dfoo_json_dir_to_kicad_footprint PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-json-dfoo\".*BUSPCI\\.kicad_mod")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_json_dir_auto_to_gftp
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_DFOO_JSON_DIR}"
              --input-format auto --format auto)
    set_tests_properties(kicad_symbol_toolkit_convert_dfoo_json_dir_auto_to_gftp PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-json-dfoo\".*BUSPCI\\.gftp")

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_xml_dir_to_ir
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_DFOO_XML_DIR}"
              --input-format disa-xml-dfoo --format footprint-ir-json)
    set_tests_properties(kicad_symbol_toolkit_convert_dfoo_xml_dir_to_ir PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-xml-dfoo\".*BUSPCI\\.json")

    add_test(NAME kicad_symbol_toolkit_symbol_to_footprint_blocked
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_FOOTPRINT_CROSS_KIND_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_ABSENT="${KICAD_INTEROP_FOOTPRINT_CROSS_KIND_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=1
              -DKICAD_INTEROP_EXPECTED_STDOUT=UNSUPPORTED_EXPORT
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format kicad-footprint --output "${KICAD_INTEROP_FOOTPRINT_CROSS_KIND_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_schematic_compare_source_unsupported
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_PHASE29_COMPARE_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_ABSENT="${KICAD_INTEROP_PHASE29_COMPARE_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=SCHEMATIC_COMPARE_SOURCE_UNSUPPORTED
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SCHEMATIC}"
              --format kicad-schematic --compare-source does-not-exist.kicad_sch
              --output "${KICAD_INTEROP_PHASE29_COMPARE_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_schematic_bad_parse
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=1
              -DKICAD_INTEROP_EXPECTED_STDOUT=CPP_SEXPR_PARSE_ERROR
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input "${KICAD_INTEROP_BAD_SCHEMATIC}")

    add_test(NAME kicad_symbol_toolkit_schematic_unsupported_export
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=1
              -DKICAD_INTEROP_EXPECTED_STDOUT=UNSUPPORTED_SCHEMATIC_EXPORT
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SCHEMATIC}"
              --format symbol-ir-json)

    add_test(NAME kicad_symbol_toolkit_schematic_missing_input
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=3
              -DKICAD_INTEROP_EXPECTED_STDOUT=CLI_IO_ERROR
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> inspect --input missing-schematic.kicad_sch)

    add_test(NAME kicad_symbol_toolkit_write_artifact
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_REMOVE_BEFORE="${KICAD_INTEROP_PHASE26_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_PRESENT="${KICAD_INTEROP_PHASE26_OUTPUT}"
              -DKICAD_INTEROP_EXPECT_NONEMPTY="${KICAD_INTEROP_PHASE26_OUTPUT}"
              -DKICAD_INTEROP_EXPECTED_EXIT=0
              -DKICAD_INTEROP_EXPECTED_STDOUT=content.:\"\".*outputFiles.:\\[\".*phase26-symbol-ir\\.json\"\\]
              -DKICAD_INTEROP_EXPECTED_STDOUT_ABSENT=symbols
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format symbol-ir-json --filename phase26 --output "${KICAD_INTEROP_PHASE26_OUTPUT}")

    add_test(NAME kicad_symbol_toolkit_convert_symbol_json
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format symbol-ir-json --filename tlp250)
    set_tests_properties(kicad_symbol_toolkit_convert_symbol_json PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"kicad-symbol-lib\".*\"formatId\":\"symbol-ir-json\"")

    add_test(NAME kicad_symbol_toolkit_convert_symbol_auto_native
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --input-format auto --format auto --filename tlp250)
    set_tests_properties(kicad_symbol_toolkit_convert_symbol_auto_native PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"kicad-symbol-lib\".*tlp250\\.kicad_sym")

    add_test(NAME kicad_symbol_toolkit_convert_gsch_to_kicad
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_GSCH_4XXX}"
              --format kicad-symbol-lib --filename 4xxx)
    set_tests_properties(kicad_symbol_toolkit_convert_gsch_to_kicad PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"gsch-symbol-lib\".*\"formatId\":\"kicad-symbol-lib\"")

    add_test(NAME kicad_symbol_toolkit_convert_gsch_text
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_GSCH_74XGXX}"
              --format gsch-symbol-lib --filename 74xGxx)
    set_tests_properties(kicad_symbol_toolkit_convert_gsch_text PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"gsch-symbol-lib\".*gsch_symbol_lib")

    add_test(NAME kicad_symbol_toolkit_convert_disa_json_to_symbol_json
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_DISA_JSON}"
              --input-format disa-json-dsym --format symbol-ir-json --filename video_schlib_VCC)
    set_tests_properties(kicad_symbol_toolkit_convert_disa_json_to_symbol_json PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-json-dsym\".*\"formatId\":\"symbol-ir-json\"")

    add_test(NAME kicad_symbol_toolkit_convert_disa_xml_to_symbol_json
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_DISA_XML}"
              --input-format disa-xml-dsym --format symbol-ir-json --filename video_schlib_VCC)
    set_tests_properties(kicad_symbol_toolkit_convert_disa_xml_to_symbol_json PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-xml-dsym\".*\"formatId\":\"symbol-ir-json\"")

    add_test(NAME kicad_symbol_toolkit_convert_disa_xml_auto_to_gsym
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_DISA_XML}"
              --input-format auto --format auto --filename video_schlib_VCC)
    set_tests_properties(kicad_symbol_toolkit_convert_disa_xml_auto_to_gsym PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-xml-dsym\".*video_schlib_VCC\\.gsym.*\"formatId\":\"gsch-symbol-lib\".*\\(gsch_symbol_lib")

    add_test(NAME kicad_symbol_toolkit_convert_symbol_to_disa
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format disa-json-dsym,disa-xml-dsym
              --output "${CMAKE_CURRENT_BINARY_DIR}/phase28-disa")
    set_tests_properties(kicad_symbol_toolkit_convert_symbol_to_disa PROPERTIES
      PASS_REGULAR_EXPRESSION "\"outputFiles\":\\[")

    add_test(NAME kicad_symbol_toolkit_convert_disa_json_dir_to_kicad
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_DISA_JSON_DIR}"
              --input-format disa-json-dsym --format kicad-symbol-lib)
    set_tests_properties(kicad_symbol_toolkit_convert_disa_json_dir_to_kicad PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-json-dsym\".*kicad_symbol_lib")

    add_test(NAME kicad_symbol_toolkit_convert_disa_xml_dir_to_kicad
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_DISA_XML_DIR}"
              --input-format disa-xml-dsym --format kicad-symbol-lib)
    set_tests_properties(kicad_symbol_toolkit_convert_disa_xml_dir_to_kicad PROPERTIES
      PASS_REGULAR_EXPRESSION "\"formatId\":\"disa-xml-dsym\".*kicad_symbol_lib")

    add_test(NAME kicad_symbol_toolkit_convert_disa_mixed_dir_error
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=Directory.input.contains.multiple.DISA.file.families
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_DISA_MIXED_DIR}"
              --format kicad-symbol-lib)

    add_test(NAME kicad_symbol_toolkit_convert_dfoo_mixed_dir_error
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=Directory.input.contains.multiple.DISA.file.families
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_DFOO_MIXED_DIR}"
              --format kicad-footprint)

    add_test(NAME kicad_symbol_toolkit_convert_disa_empty_dir_error
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=2
              -DKICAD_INTEROP_EXPECTED_STDOUT=No.DISA.DSYM.DFOO.files.found
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_DISA_EMPTY_DIR}"
              --format kicad-symbol-lib)

    add_test(NAME kicad_symbol_toolkit_convert_disa_dir_total_size_error
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=3
              -DKICAD_INTEROP_EXPECTED_STDOUT=CLI_IO_ERROR
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_DISA_DOUBLE_JSON_DIR}"
              --input-format disa-json-dsym --format kicad-symbol-lib
              --max-bytes "${KICAD_INTEROP_DISA_TOTAL_LIMIT}")

    add_test(NAME kicad_symbol_toolkit_compare_source_success
      COMMAND kicad-symbol-toolkit convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format kicad-symbol-lib --compare-source "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --output "${CMAKE_CURRENT_BINARY_DIR}/phase28-compare-success.kicad_sym")
    set_tests_properties(kicad_symbol_toolkit_compare_source_success PROPERTIES
      PASS_REGULAR_EXPRESSION "\"outputFiles\":\\[")

    add_test(NAME kicad_symbol_toolkit_compare_source_blocks_write
      COMMAND "${CMAKE_COMMAND}"
              -DKICAD_INTEROP_EXPECTED_EXIT=1
              -DKICAD_INTEROP_EXPECTED_STDOUT=SEMANTIC_DIFF
              -DKICAD_INTEROP_REMOVE_BEFORE="${CMAKE_CURRENT_BINARY_DIR}/phase28-compare-blocked.kicad_sym"
              -DKICAD_INTEROP_EXPECT_ABSENT="${CMAKE_CURRENT_BINARY_DIR}/phase28-compare-blocked.kicad_sym"
              -P "${KICAD_INTEROP_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:kicad-symbol-toolkit> convert --input "${KICAD_INTEROP_SAMPLE_SYMBOL}"
              --format kicad-symbol-lib --compare-source "${KICAD_INTEROP_COMPARE_DIFFERENT}"
              --output "${CMAKE_CURRENT_BINARY_DIR}/phase28-compare-blocked.kicad_sym")
  endif()
endif()
