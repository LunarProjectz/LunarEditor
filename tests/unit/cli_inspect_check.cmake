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
file(REMOVE "${LUNAR_CLI_OUTPUT}.import-report.json")

execute_process(
    COMMAND "${LUNAR_CLI_EXECUTABLE}" --inspect "${LUNAR_CLI_INPUT}" --out "${LUNAR_CLI_OUTPUT}"
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE standard_output
    ERROR_VARIABLE standard_error)

if(NOT "${actual_exit}" STREQUAL "0")
    message(FATAL_ERROR
        "inspect exit mismatch: expected 0, got ${actual_exit}\n"
        "stdout:\n${standard_output}\nstderr:\n${standard_error}")
endif()
if(NOT EXISTS "${LUNAR_CLI_OUTPUT}")
    message(FATAL_ERROR "missing .lunarproj output: ${LUNAR_CLI_OUTPUT}")
endif()
if(NOT EXISTS "${LUNAR_CLI_OUTPUT}.import-report.json")
    message(FATAL_ERROR "missing Import Report output")
endif()

file(READ "${LUNAR_CLI_OUTPUT}" project_text)
if(NOT project_text MATCHES "\"schema_version\": 1")
    message(FATAL_ERROR "output is not a schema-v1 Lunar project")
endif()
if(NOT project_text MATCHES "fx\\.fused\\.fill")
    message(FATAL_ERROR "expected translated fill effect in output")
endif()

file(READ "${LUNAR_CLI_OUTPUT}.import-report.json" report_text)
if(NOT report_text MATCHES "translated_native")
    message(FATAL_ERROR "expected translated_native status in report")
endif()
if(NOT report_text MATCHES "unsupported")
    message(FATAL_ERROR "expected unsupported effect warning in report")
endif()
