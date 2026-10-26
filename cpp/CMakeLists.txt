cmake_minimum_required(VERSION 3.24)

project(disa_converter_cpp
  VERSION 0.1.0
  DESCRIPTION "DISA DSYM/DFOO to GSYM/GFTP converter"
  LANGUAGES CXX)

option(DISA_CONVERTER_CPP_BUILD_CLI "Build the native CLI." ON)
option(DISA_CONVERTER_CPP_BUILD_TESTS "Build CTest contract tests." ON)
option(DISA_CONVERTER_CPP_WARNINGS_AS_ERRORS "Treat compiler warnings as errors." OFF)
option(DISA_CONVERTER_CPP_ENABLE_CLANG_TIDY "Run clang-tidy during builds." OFF)
option(BUILD_SHARED_LIBS "Build shared libraries." OFF)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
  set(DISA_CONVERTER_CPP_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  set(DISA_CONVERTER_CPP_OS "linux")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
  set(DISA_CONVERTER_CPP_OS "macos")
else()
  message(FATAL_ERROR "Unsupported target operating system: ${CMAKE_SYSTEM_NAME}")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows" AND CMAKE_GENERATOR_PLATFORM)
  string(TOLOWER "${CMAKE_GENERATOR_PLATFORM}" DISA_CONVERTER_CPP_PROCESSOR)
else()
  string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" DISA_CONVERTER_CPP_PROCESSOR)
endif()
if(DISA_CONVERTER_CPP_PROCESSOR MATCHES "^(x64|x86_64|amd64)$")
  set(DISA_CONVERTER_CPP_ARCH "x86_64")
elseif(DISA_CONVERTER_CPP_PROCESSOR MATCHES "^(arm64|aarch64)$")
  set(DISA_CONVERTER_CPP_ARCH "arm64")
else()
  message(FATAL_ERROR "Unsupported target architecture: ${DISA_CONVERTER_CPP_PROCESSOR}")
endif()

if(DISA_CONVERTER_CPP_ENABLE_CLANG_TIDY)
  find_program(DISA_CONVERTER_CPP_CLANG_TIDY_EXE NAMES clang-tidy)
  if(NOT DISA_CONVERTER_CPP_CLANG_TIDY_EXE)
    message(FATAL_ERROR "DISA_CONVERTER_CPP_ENABLE_CLANG_TIDY=ON requires clang-tidy in PATH.")
  endif()
  set(CMAKE_CXX_CLANG_TIDY "${DISA_CONVERTER_CPP_CLANG_TIDY_EXE}")
endif()

function(disa_converter_configure_warnings target_name)
  if(MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /permissive-)
    if(DISA_CONVERTER_CPP_WARNINGS_AS_ERRORS)
      target_compile_options(${target_name} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    if(DISA_CONVERTER_CPP_WARNINGS_AS_ERRORS)
      target_compile_options(${target_name} PRIVATE -Werror)
    endif()
  endif()
endfunction()

include(cmake/DisaConverterDependencies.cmake)
disa_converter_configure_production_deps()

add_library(disa_converter_core STATIC
  src/formats.cpp
  src/sexpr_tokenizer.cpp
  src/sexpr_parser.cpp
  src/sexpr_printer.cpp
  src/disa_symbol_common.cpp
  src/disa_symbol_defaults.cpp
  src/disa_xml_document.cpp
  src/disa_xml_namespace.cpp
  src/disa_standard.cpp
  src/disa_semantic_validation.cpp
  src/disa_reference_graph.cpp
  src/disa_xml.cpp
  src/disa_symbol_package.cpp
  src/disa_symbol_geometry.cpp
  src/disa_symbol_ellipse.cpp
  src/disa_geometry.cpp
  src/gsym_exporter.cpp
  src/disa_footprint_xml.cpp
  src/footprint_geometry.cpp
  src/footprint_ir.cpp
  src/gftp_exporter.cpp
  src/footprint_exporter.cpp
  src/converter.cpp
  src/core_contract.cpp)

target_compile_features(disa_converter_core PUBLIC cxx_std_20)
target_include_directories(disa_converter_core
  PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
target_compile_definitions(disa_converter_core
  PUBLIC DISA_CONVERTER_CPP_VERSION="${PROJECT_VERSION}"
  PRIVATE
    DISA_CONVERTER_CPP_OS="${DISA_CONVERTER_CPP_OS}"
    DISA_CONVERTER_CPP_ARCH="${DISA_CONVERTER_CPP_ARCH}")
target_link_libraries(disa_converter_core
  PRIVATE nlohmann_json::nlohmann_json ${DISA_CONVERTER_CPP_PUGIXML_TARGET})
disa_converter_configure_warnings(disa_converter_core)
add_library(DisaConverter::Core ALIAS disa_converter_core)

if(DISA_CONVERTER_CPP_BUILD_CLI)
  add_executable(disa-converter
    cli/artifact_filename.cpp
    cli/input_loader.cpp
    cli/main.cpp)
  target_link_libraries(disa-converter PRIVATE DisaConverter::Core)
  if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    target_link_libraries(disa-converter PRIVATE shell32)
  endif()
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_link_options(disa-converter PRIVATE -static-libstdc++ -static-libgcc)
  endif()
  disa_converter_configure_warnings(disa-converter)
endif()

if(DISA_CONVERTER_CPP_BUILD_TESTS)
  include(CTest)
  function(disa_converter_add_test test_name test_source)
    add_executable(${test_name} ${test_source})
    target_link_libraries(${test_name} PRIVATE DisaConverter::Core)
    target_compile_definitions(${test_name}
      PRIVATE DISA_CONVERTER_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
    disa_converter_configure_warnings(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
  endfunction()
  disa_converter_add_test(disa_converter_contract_tests tests/conversion_contract_test.cpp)
  disa_converter_add_test(disa_converter_edge_tests tests/converter_edge_test.cpp)
  disa_converter_add_test(disa_converter_custom_layer_tests tests/dfoo_custom_layer_test.cpp)
  disa_converter_add_test(disa_converter_ellipse_tests tests/symbol_ellipse_test.cpp)
  disa_converter_add_test(disa_converter_standard_tests tests/standard_rules_test.cpp)
  disa_converter_add_test(disa_converter_subpart_tests tests/symbol_subpart_test.cpp)
  add_executable(disa_converter_stdout_schema_tests tests/stdout_schema_test.cpp)
  target_link_libraries(disa_converter_stdout_schema_tests
    PRIVATE DisaConverter::Core nlohmann_json::nlohmann_json)
  target_compile_definitions(disa_converter_stdout_schema_tests
    PRIVATE DISA_CONVERTER_FIXTURE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/..")
  disa_converter_configure_warnings(disa_converter_stdout_schema_tests)
  add_test(NAME disa_converter_stdout_schema_tests COMMAND disa_converter_stdout_schema_tests)
  add_executable(disa_converter_xml_document_tests
    tests/disa_xml_document_test.cpp
    src/disa_xml_document.cpp)
  target_compile_features(disa_converter_xml_document_tests PRIVATE cxx_std_20)
  target_link_libraries(disa_converter_xml_document_tests PRIVATE ${DISA_CONVERTER_CPP_PUGIXML_TARGET})
  disa_converter_configure_warnings(disa_converter_xml_document_tests)
  add_test(NAME disa_converter_xml_document_tests COMMAND disa_converter_xml_document_tests)

  disa_converter_add_test(disa_converter_gftp_guard_tests tests/gftp_guard_test.cpp)
  disa_converter_add_test(disa_converter_sexpr_tests tests/sexpr_test.cpp)
  disa_converter_add_test(disa_converter_cli_io_tests tests/cli_io_test.cpp)
  disa_converter_add_test(disa_converter_padstack_index_tests tests/padstack_index_test.cpp)
  disa_converter_add_test(disa_converter_parse_projection_tests tests/parse_projection_test.cpp)
  disa_converter_add_test(disa_converter_rectangle_chamfer_tests tests/rectangle_chamfer_test.cpp)

  if(DISA_CONVERTER_CPP_BUILD_CLI)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    add_test(NAME disa_converter_native_readback
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/test-disa-semantics.py" $<TARGET_FILE:disa-converter>)
    add_test(NAME disa_converter_forward_corpus_tests
      COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../scripts/test-forward-corpus.py" $<TARGET_FILE:disa-converter>)
    set(DISA_CONVERTER_EXPECT_CLI_RESULT "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ExpectCliResult.cmake")
    function(disa_converter_add_conversion_smoke test_name input_file output_format output_file)
      add_test(NAME ${test_name}
        COMMAND "${CMAKE_COMMAND}"
                -DDISA_CONVERTER_REMOVE_BEFORE="${output_file}"
                -DDISA_CONVERTER_EXPECT_NONEMPTY="${output_file}"
                -DDISA_CONVERTER_EXPECTED_EXIT=0
                -DDISA_CONVERTER_EXPECTED_STDOUT=\"ok\":true
                -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
                $<TARGET_FILE:disa-converter> convert --input "${input_file}"
                --format "${output_format}" --output "${output_file}")
    endfunction()
    disa_converter_add_conversion_smoke(
      disa_converter_xml_dsym_to_gsym
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
      gsch-symbol-lib "${CMAKE_CURRENT_BINARY_DIR}/smoke-xml.gsym")
    disa_converter_add_conversion_smoke(
      disa_converter_xml_dfoo_to_gftp
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-smd.dfoo"
      gftp-footprint "${CMAKE_CURRENT_BINARY_DIR}/smoke-xml.gftp")
    add_test(NAME disa_converter_stdin_dsym
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_STDIN_FILE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
              -DDISA_CONVERTER_EXPECTED_EXIT=0
              -DDISA_CONVERTER_EXPECTED_STDOUT=gsch-symbol-lib
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> convert --input - --input-format disa-xml-dsym --format auto)

    set(DISA_CONVERTER_BATCH_DIR "${CMAKE_CURRENT_BINARY_DIR}/dsym-batch")
    file(REMOVE_RECURSE "${DISA_CONVERTER_BATCH_DIR}")
    file(MAKE_DIRECTORY "${DISA_CONVERTER_BATCH_DIR}")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
                   "${DISA_CONVERTER_BATCH_DIR}/a.xml.dsym" COPYONLY)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
                   "${DISA_CONVERTER_BATCH_DIR}/b.dsym" COPYONLY)
    file(WRITE "${DISA_CONVERTER_BATCH_DIR}/ignored.json.dsym" "{}")
    disa_converter_add_conversion_smoke(
      disa_converter_dsym_directory
      "${DISA_CONVERTER_BATCH_DIR}" auto "${CMAKE_CURRENT_BINARY_DIR}/batch.gsym")

    set(DISA_CONVERTER_DFOO_BATCH_DIR "${CMAKE_CURRENT_BINARY_DIR}/dfoo-batch")
    set(DISA_CONVERTER_DFOO_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/dfoo-batch-output")
    file(REMOVE_RECURSE "${DISA_CONVERTER_DFOO_BATCH_DIR}" "${DISA_CONVERTER_DFOO_OUTPUT_DIR}")
    file(MAKE_DIRECTORY "${DISA_CONVERTER_DFOO_BATCH_DIR}" "${DISA_CONVERTER_DFOO_OUTPUT_DIR}")
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-smd.dfoo"
                   "${DISA_CONVERTER_DFOO_BATCH_DIR}/a.xml.dfoo" COPYONLY)
    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-smd.dfoo"
                   "${DISA_CONVERTER_DFOO_BATCH_DIR}/b.dfoo" COPYONLY)
    file(WRITE "${DISA_CONVERTER_DFOO_BATCH_DIR}/ignored.json.dfoo" "{}")
    add_test(NAME disa_converter_dfoo_directory
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_EXPECT_PRESENT="${DISA_CONVERTER_DFOO_OUTPUT_DIR}/a.gftp"
              -DDISA_CONVERTER_EXPECTED_EXIT=0
              -DDISA_CONVERTER_EXPECTED_STDOUT="footprintCount":2
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> convert --input "${DISA_CONVERTER_DFOO_BATCH_DIR}"
              --format auto --output "${DISA_CONVERTER_DFOO_OUTPUT_DIR}")

    add_test(NAME disa_converter_max_bytes
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_EXPECTED_EXIT=3
              -DDISA_CONVERTER_EXPECTED_STDOUT=CLI_IO_ERROR
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> convert
              --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym" --max-bytes 1)

    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/retired.json.dsym" "{}")
    foreach(DISA_CONVERTER_JSON_FORMAT IN ITEMS disa-json-dsym disa-json-dfoo)
      add_test(NAME disa_converter_reject_${DISA_CONVERTER_JSON_FORMAT}
        COMMAND "${CMAKE_COMMAND}"
                -DDISA_CONVERTER_EXPECTED_EXIT=2
                -DDISA_CONVERTER_EXPECTED_STDOUT=JSON.DISA.input.is.no.longer.supported
                -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
                $<TARGET_FILE:disa-converter> convert
                --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
                --input-format ${DISA_CONVERTER_JSON_FORMAT})
    endforeach()
    add_test(NAME disa_converter_reject_auto_json
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_EXPECTED_EXIT=1
              -DDISA_CONVERTER_EXPECTED_STDOUT=JSON.DISA.input.is.no.longer.supported
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
                $<TARGET_FILE:disa-converter> convert --input "${CMAKE_CURRENT_BINARY_DIR}/retired.json.dsym")
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/incomplete.dsym" "<Future/>")
    add_test(NAME disa_converter_incomplete_conversion
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_REMOVE_BEFORE="${CMAKE_CURRENT_BINARY_DIR}/incomplete.gsym"
              -DDISA_CONVERTER_EXPECT_ABSENT="${CMAKE_CURRENT_BINARY_DIR}/incomplete.gsym"
              -DDISA_CONVERTER_EXPECTED_EXIT=1
              -DDISA_CONVERTER_EXPECTED_STDOUT=XML_NAMESPACE_MISMATCH
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> convert --input "${CMAKE_CURRENT_BINARY_DIR}/incomplete.dsym"
              --output "${CMAKE_CURRENT_BINARY_DIR}/incomplete.gsym")
    string(CONCAT DISA_CONVERTER_RETIRED_OPTION "--require-" "native")
    add_test(NAME disa_converter_reject_retired_option
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_EXPECTED_EXIT=2
              -DDISA_CONVERTER_EXPECTED_STDOUT=CLI_ARGUMENT_ERROR.*Unknown.option
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> convert --input "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/standard-symbol.dsym"
              ${DISA_CONVERTER_RETIRED_OPTION})
    add_test(NAME disa_converter_version COMMAND disa-converter --version)
    set_tests_properties(disa_converter_version PROPERTIES PASS_REGULAR_EXPRESSION "disa-converter")
    add_test(NAME disa_converter_bad_argument
      COMMAND "${CMAKE_COMMAND}"
              -DDISA_CONVERTER_EXPECTED_EXIT=2
              -DDISA_CONVERTER_EXPECTED_STDOUT=CLI_ARGUMENT_ERROR
              -P "${DISA_CONVERTER_EXPECT_CLI_RESULT}" --
              $<TARGET_FILE:disa-converter> --bad-option)
  endif()
endif()
