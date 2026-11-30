if(NOT DEFINED LUNAR_CLI_EXECUTABLE)
    message(FATAL_ERROR "LUNAR_CLI_EXECUTABLE is required")
endif()
if(NOT DEFINED LUNAR_CLI_EXPECTED_EXIT)
    message(FATAL_ERROR "LUNAR_CLI_EXPECTED_EXIT is required")
endif()

execute_process(
    COMMAND "${LUNAR_CLI_EXECUTABLE}" ${LUNAR_CLI_ARGUMENTS}
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE standard_output
    ERROR_VARIABLE standard_error)

if(NOT "${actual_exit}" STREQUAL "${LUNAR_CLI_EXPECTED_EXIT}")
    message(FATAL_ERROR
        "lunar_cli exit code mismatch: expected ${LUNAR_CLI_EXPECTED_EXIT}, got ${actual_exit}\n"
        "stdout:\n${standard_output}\nstderr:\n${standard_error}")
endif()

if(LUNAR_CLI_EXPECTED_STDOUT_EMPTY AND NOT standard_output STREQUAL "")
    message(FATAL_ERROR "Expected empty stdout, got:\n${standard_output}")
endif()
if(LUNAR_CLI_EXPECTED_STDERR_EMPTY AND NOT standard_error STREQUAL "")
    message(FATAL_ERROR "Expected empty stderr, got:\n${standard_error}")
endif()

if(LUNAR_CLI_EXPECTED_STDOUT AND NOT standard_output MATCHES "${LUNAR_CLI_EXPECTED_STDOUT}")
    message(FATAL_ERROR
        "stdout did not match '${LUNAR_CLI_EXPECTED_STDOUT}':\n${standard_output}")
endif()
if(LUNAR_CLI_EXPECTED_STDERR AND NOT standard_error MATCHES "${LUNAR_CLI_EXPECTED_STDERR}")
    message(FATAL_ERROR
        "stderr did not match '${LUNAR_CLI_EXPECTED_STDERR}':\n${standard_error}")
endif()
