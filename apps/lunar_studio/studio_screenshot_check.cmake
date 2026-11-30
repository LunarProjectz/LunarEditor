file(REMOVE "${LUNAR_STUDIO_SCREENSHOT}")

execute_process(
    COMMAND "${LUNAR_STUDIO_EXECUTABLE}" --screenshot "${LUNAR_STUDIO_SCREENSHOT}"
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE standard_output
    ERROR_VARIABLE standard_error)

if(NOT "${actual_exit}" STREQUAL "0")
    message(FATAL_ERROR
        "studio screenshot exit mismatch: expected 0, got ${actual_exit}\n"
        "stdout:\n${standard_output}\nstderr:\n${standard_error}")
endif()

execute_process(
    COMMAND "${CMAKE_COMMAND}" -E env "LUNAR_STUDIO_SCREENSHOT=${LUNAR_STUDIO_SCREENSHOT}"
        "${LUNAR_STUDIO_TEST}" screenshot
    RESULT_VARIABLE check_exit
    OUTPUT_VARIABLE check_output
    ERROR_VARIABLE check_error)
if(NOT "${check_exit}" STREQUAL "0")
    message(FATAL_ERROR "Screenshot verification failed:\n${check_output}\n${check_error}")
endif()
