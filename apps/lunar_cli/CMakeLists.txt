find_package(PNG REQUIRED)

add_library(lunar_cli_options STATIC
    cli_options.cpp
    golden_runner.cpp
    png_io.cpp)
target_include_directories(lunar_cli_options PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lunar_cli_options PRIVATE
    LUNAR_VERSION="${PROJECT_VERSION}"
    LUNAR_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders"
    LUNAR_GOLDEN_DIR="${PROJECT_SOURCE_DIR}/tests/golden/fixtures")
target_link_libraries(lunar_cli_options PUBLIC lunar_io_aep lunar_gpu PNG::PNG)

add_executable(lunar_cli main.cpp)
target_link_libraries(lunar_cli PRIVATE lunar_cli_options)
