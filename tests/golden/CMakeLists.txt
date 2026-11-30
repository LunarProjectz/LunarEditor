find_package(Catch2 3 REQUIRED CONFIG)

add_executable(lunar_golden_tests
    frame.cpp
    gpu_shader_golden_test.cpp)
target_link_libraries(lunar_golden_tests PRIVATE lunar_gpu Catch2::Catch2WithMain)
target_compile_definitions(lunar_golden_tests PRIVATE
    LUNAR_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders"
    LUNAR_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
catch_discover_tests(lunar_golden_tests
    TEST_PREFIX "golden/"
    DISCOVERY_MODE PRE_TEST
    PROPERTIES LABELS "golden;gpu")
