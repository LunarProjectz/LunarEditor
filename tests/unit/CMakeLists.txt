find_package(Catch2 3 REQUIRED CONFIG)

add_executable(lunar_unit_tests
    cli_options_test.cpp
    fx_metadata_test.cpp
    test_cli_run.cpp)
target_link_libraries(lunar_unit_tests PRIVATE lunar_cli_options Catch2::Catch2WithMain)
target_compile_definitions(lunar_unit_tests PRIVATE
    LUNAR_EXPECTED_VERSION="${PROJECT_VERSION}"
    LUNAR_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

include(Catch)
catch_discover_tests(lunar_unit_tests
    TEST_PREFIX "unit/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit")

add_executable(lunar_core_tests
    core_bezier_test.cpp
    core_graph_curve_test.cpp
    core_command_stack_test.cpp
    core_document_test.cpp
    core_time_test.cpp
    core_entity_id_test.cpp
    core_values_test.cpp
    core_keyframe_test.cpp
    core_scene_test.cpp
    core_project_test.cpp
    core_project_json_test.cpp
    core_evaluator_test.cpp
    core_expression_test.cpp
    core_roving_test.cpp)
target_link_libraries(lunar_core_tests PRIVATE lunar_core Catch2::Catch2WithMain)
catch_discover_tests(lunar_core_tests
    TEST_PREFIX "unit/core/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit;core")

add_executable(lunar_core_portable_time_tests
    core_time_test.cpp
    ${PROJECT_SOURCE_DIR}/libs/lunar_core/src/time.cpp)
target_include_directories(lunar_core_portable_time_tests PRIVATE
    ${PROJECT_SOURCE_DIR}/libs/lunar_core/include)
target_compile_definitions(lunar_core_portable_time_tests PRIVATE LUNAR_CORE_FORCE_PORTABLE_INT_MATH)
target_link_libraries(lunar_core_portable_time_tests PRIVATE Catch2::Catch2WithMain)
catch_discover_tests(lunar_core_portable_time_tests
    TEST_PREFIX "unit/core/portable/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit;core;portable")

add_executable(lunar_aep_tests
    aep_effect_map_test.cpp
    aep_importer_test.cpp
    aep_parser_test.cpp
    aep_translator_test.cpp)
target_link_libraries(lunar_aep_tests PRIVATE lunar_io_aep lunar_gpu Catch2::Catch2WithMain)
target_compile_definitions(lunar_aep_tests PRIVATE LUNAR_PROJECT_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
catch_discover_tests(lunar_aep_tests
    TEST_PREFIX "unit/aep/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit;aep")

add_executable(lunar_gpu_tests
    gpu_device_test.cpp
    gpu_render_executor_test.cpp
    gpu_render_graph_test.cpp
    gpu_shader_loader_test.cpp
    gpu_shader_module_test.cpp
    gpu_texture_pool_test.cpp
    gpu_xxhash64_test.cpp)
target_link_libraries(lunar_gpu_tests PRIVATE lunar_gpu Catch2::Catch2WithMain)
target_compile_definitions(lunar_gpu_tests PRIVATE LUNAR_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders")
catch_discover_tests(lunar_gpu_tests
    TEST_PREFIX "unit/gpu/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "unit;gpu")

add_test(NAME lunar_cli.help
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_ARGUMENTS=--help"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=Usage:"
        -DLUNAR_CLI_EXPECTED_STDERR_EMPTY=TRUE
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.help PROPERTIES LABELS "cli")

add_test(NAME lunar_cli.no_args
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=Usage:"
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

add_test(NAME lunar_cli.inspect
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_INPUT=${PROJECT_SOURCE_DIR}/tests/fixtures/synthetic.aep"
        "-DLUNAR_CLI_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/inspect/synthetic.lunarproj"
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_inspect_check.cmake")
set_tests_properties(lunar_cli.inspect PROPERTIES LABELS "cli")

add_test(NAME lunar_cli.render_frame
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_INPUT=${PROJECT_SOURCE_DIR}/tests/golden/fixtures/solid_project.lunarproj"
        "-DLUNAR_CLI_OUTPUT=${CMAKE_CURRENT_BINARY_DIR}/render/solid_frame.png"
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_render_check.cmake")
set_tests_properties(lunar_cli.render_frame PROPERTIES LABELS "cli;gpu")

add_test(NAME lunar_cli.run_golden_tests
    COMMAND ${CMAKE_COMMAND}
        "-DLUNAR_CLI_EXECUTABLE=$<TARGET_FILE:lunar_cli>"
        "-DLUNAR_CLI_ARGUMENTS=--run-golden-tests"
        -DLUNAR_CLI_EXPECTED_EXIT=0
        "-DLUNAR_CLI_EXPECTED_STDOUT=golden tests passed: 22 scenes"
        -DLUNAR_CLI_EXPECTED_STDERR_EMPTY=TRUE
        -P "${CMAKE_CURRENT_LIST_DIR}/cli_process_check.cmake")
set_tests_properties(lunar_cli.run_golden_tests PROPERTIES LABELS "cli;gpu;golden")
