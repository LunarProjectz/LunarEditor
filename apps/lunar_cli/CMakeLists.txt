add_library(lunar_cli_options STATIC cli_options.cpp)
target_include_directories(lunar_cli_options PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lunar_cli_options PRIVATE LUNAR_VERSION="${PROJECT_VERSION}")
target_link_libraries(lunar_cli_options PUBLIC lunar_io_aep)

add_executable(lunar_cli main.cpp)
target_link_libraries(lunar_cli PRIVATE lunar_cli_options)
