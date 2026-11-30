if(NOT DEFINED LUNAR_CLI_EXECUTABLE)
    message(FATAL_ERROR "LUNAR_CLI_EXECUTABLE is required")
endif()
if(NOT DEFINED LUNAR_CLI_INPUT)
    message(FATAL_ERROR "LUNAR_CLI_INPUT is required")
endif()
if(NOT DEFINED LUNAR_CLI_OUTPUT)
    message(FATAL_ERROR "LUNAR_CLI_OUTPUT is required")
endif()

file(REMOVE "${LUNAR_CLI_OUTPUT}")

execute_process(
    COMMAND "${LUNAR_CLI_EXECUTABLE}"
        --render-frame "${LUNAR_CLI_INPUT}"
        --frame 0
        --out "${LUNAR_CLI_OUTPUT}"
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE standard_output
    ERROR_VARIABLE standard_error)

if(NOT "${actual_exit}" STREQUAL "0")
    message(FATAL_ERROR
        "render-frame exit mismatch: expected 0, got ${actual_exit}\n"
        "stdout:\n${standard_output}\nstderr:\n${standard_error}")
endif()
if(NOT EXISTS "${LUNAR_CLI_OUTPUT}")
    message(FATAL_ERROR "missing PNG output: ${LUNAR_CLI_OUTPUT}")
endif()

file(READ "${LUNAR_CLI_OUTPUT}" png_signature HEX LIMIT 8)
if(NOT png_signature STREQUAL "89504e470d0a1a0a")
    message(FATAL_ERROR "output is not a PNG: ${png_signature}")
endif()
if(NOT standard_output MATCHES "Rendered")
    message(FATAL_ERROR "missing render summary in stdout:\n${standard_output}")
endif()
