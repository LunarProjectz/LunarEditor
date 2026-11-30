if(NOT DEFINED LUNAR_STUDIO_EXECUTABLE)
    message(FATAL_ERROR "LUNAR_STUDIO_EXECUTABLE is required")
endif()
if(NOT DEFINED LUNAR_STUDIO_SCREENSHOT)
    message(FATAL_ERROR "LUNAR_STUDIO_SCREENSHOT is required")
endif()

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
if(NOT EXISTS "${LUNAR_STUDIO_SCREENSHOT}")
    message(FATAL_ERROR "missing studio screenshot: ${LUNAR_STUDIO_SCREENSHOT}")
endif()

file(READ "${LUNAR_STUDIO_SCREENSHOT}" header HEX LIMIT 24)
string(SUBSTRING "${header}" 0 16 signature)
if(NOT signature STREQUAL "89504e470d0a1a0a")
    message(FATAL_ERROR "studio screenshot is not a PNG: ${signature}")
endif()
string(SUBSTRING "${header}" 32 8 width_hex)
string(SUBSTRING "${header}" 40 8 height_hex)
math(EXPR width "0x${width_hex}")
math(EXPR height "0x${height_hex}")
if(NOT width EQUAL 1600 OR NOT height EQUAL 1000)
    message(FATAL_ERROR "studio screenshot is ${width}x${height}; expected 1600x1000")
endif()
