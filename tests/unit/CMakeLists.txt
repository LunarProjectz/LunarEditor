if(BUILD_TESTING AND NOT CMAKE_TOOLCHAIN_FILE)
    message(FATAL_ERROR
        "Catch2 tests require vcpkg manifest mode. Set VCPKG_ROOT to the vcpkg checkout before configuring.")
endif()

find_package(Catch2 3 REQUIRED CONFIG)

add_executable(lunar_unit_tests cli_options_test.cpp test_cli_run.cpp)
target_link_libraries(lunar_unit_tests PRIVATE lunar_cli_options Catch2::Catch2WithMain)
target_compile_definitions(lunar_unit_tests PRIVATE LUNAR_EXPECTED_VERSION="${PROJECT_VERSION}")

include(Catch)
catch_discover_tests(lunar_unit_tests
    TEST_PREFIX "unit/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit")

add_test(NAME lunar_cli.help
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_ARGUMENTS=--help"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=Usage: lunar_cli"
        -DLUNAR_CLI_EXPECTED_STDERR_EMPTY=TRUE
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.help PROPERTIES LABELS "cli")

add_test(NAME lunar_cli.no_args
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=Usage: lunar_cli"
        -DLUNAR_CLI_EXPECTED_STDERR_EMPTY=TRUE
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.no_args PROPERTIES LABELS "cli")

add_test(NAME lunar_cli.version
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_ARGUMENTS=--version"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=lunar_cli [0-9]+\\.[0-9]+\\.[0-9]+"
        -DLUNAR_CLI_EXPECTED_STDERR_EMPTY=TRUE
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.version PROPERTIES LABELS "cli")

add_test(NAME lunar_cli.unknown_option
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_ARGUMENTS=--nope"
        -DLUNAR_CLI_EXPECTED_EXIT=2
        -DLUNAR_CLI_EXPECTED_STDOUT_EMPTY=TRUE
        "-DLUNAR_CLI_EXPECTED_STDERR=unknown option '--nope'"
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.unknown_option PROPERTIES LABELS "cli")
