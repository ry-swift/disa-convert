foreach(required CLI INPUT_XML NATIVE_FORMAT NATIVE_OUTPUT XML_OUTPUT CORRUPT_OUTPUT)
  if(NOT DEFINED DISA_CONVERTER_${required})
    message(FATAL_ERROR "DISA_CONVERTER_${required} is required.")
  endif()
endforeach()

function(run_conversion label expected_exit)
  execute_process(
    COMMAND "${DISA_CONVERTER_CLI}" convert ${ARGN}
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr)
  if(NOT actual_exit EQUAL expected_exit)
    message(FATAL_ERROR "${label}: expected exit ${expected_exit}, got ${actual_exit}.\nstdout: ${stdout}\nstderr: ${stderr}")
  endif()
  if(expected_exit EQUAL 0 AND NOT stdout MATCHES "\\\"ok\\\":true")
    message(FATAL_ERROR "${label}: stdout did not report success: ${stdout}")
  endif()
  set(${label}_stdout "${stdout}" PARENT_SCOPE)
endfunction()

file(REMOVE "${DISA_CONVERTER_NATIVE_OUTPUT}" "${DISA_CONVERTER_XML_OUTPUT}" "${DISA_CONVERTER_CORRUPT_OUTPUT}")
run_conversion(forward 0 --input "${DISA_CONVERTER_INPUT_XML}" --format "${DISA_CONVERTER_NATIVE_FORMAT}"
               --require-native --output "${DISA_CONVERTER_NATIVE_OUTPUT}")
if(NOT forward_stdout MATCHES "\\\"nativeComplete\\\":true" OR NOT EXISTS "${DISA_CONVERTER_NATIVE_OUTPUT}")
  message(FATAL_ERROR "forward: native artifact is missing or partial.")
endif()

run_conversion(reverse 0 --input "${DISA_CONVERTER_NATIVE_OUTPUT}" --format auto --output "${DISA_CONVERTER_XML_OUTPUT}")
if(NOT EXISTS "${DISA_CONVERTER_XML_OUTPUT}")
  message(FATAL_ERROR "reverse: XML artifact is missing.")
endif()

file(READ "${DISA_CONVERTER_NATIVE_OUTPUT}" native_text)
string(REGEX REPLACE
       "(\\\"__disa_converter_ast_v1__000000__checksum\\\"[ \t\r\n]*\\\")[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]"
       "\\1ffffffffffffffff" corrupt_text "${native_text}")
if(corrupt_text STREQUAL native_text)
  message(FATAL_ERROR "Unable to locate payload checksum property.")
endif()
file(WRITE "${DISA_CONVERTER_CORRUPT_OUTPUT}" "${corrupt_text}")
set(corrupt_xml "${DISA_CONVERTER_XML_OUTPUT}.corrupt")
file(REMOVE "${corrupt_xml}")
run_conversion(corrupt 1 --input "${DISA_CONVERTER_CORRUPT_OUTPUT}" --format auto --output "${corrupt_xml}")
if(NOT corrupt_stdout MATCHES "LOSSLESS_SOURCE_AST_INVALID" OR EXISTS "${corrupt_xml}")
  message(FATAL_ERROR "corrupt: invalid payload was restored or reported the wrong diagnostic.")
endif()
