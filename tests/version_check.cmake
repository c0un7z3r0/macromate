execute_process(COMMAND "${PROGRAM}" --version
    RESULT_VARIABLE result OUTPUT_VARIABLE output ERROR_VARIABLE error
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT result STREQUAL "0" OR NOT output STREQUAL "MacroMate ${EXPECTED_VERSION}" OR NOT error STREQUAL "")
    message(FATAL_ERROR "Unexpected version result: ${result}; stdout='${output}'; stderr='${error}'")
endif()
