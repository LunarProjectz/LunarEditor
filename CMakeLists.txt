cmake_minimum_required(VERSION 3.25)

# Export VCPKG_ROOT to enable vcpkg manifest mode for dependency-consuming targets.
if(DEFINED ENV{VCPKG_ROOT} AND NOT "$ENV{VCPKG_ROOT}" STREQUAL "" AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        CACHE FILEPATH "vcpkg toolchain file")
endif()

project(LunarEditor VERSION 0.1.0 LANGUAGES CXX)

include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/W4 /WX /permissive- /Zc:__cplusplus /utf-8)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

add_subdirectory(libs/lunar_core)
add_subdirectory(libs/lunar_gpu)
add_subdirectory(libs/lunar_io_aep)
add_subdirectory(apps/lunar_cli)

if(BUILD_TESTING)
    add_subdirectory(tests/unit)
    add_subdirectory(tests/golden)
endif()
