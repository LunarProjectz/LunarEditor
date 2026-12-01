cmake_minimum_required(VERSION 3.25)

# Export VCPKG_ROOT to enable vcpkg manifest mode for dependency-consuming targets.
if(DEFINED ENV{VCPKG_ROOT} AND NOT "$ENV{VCPKG_ROOT}" STREQUAL "" AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"
        CACHE FILEPATH "vcpkg toolchain file")
endif()

project(LunarEditor VERSION 0.1.0 LANGUAGES CXX)

if(APPLE AND EXISTS "/opt/homebrew/opt/qtbase")
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/qtbase")
endif()

include(CTest)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/W4 /WX /permissive- /Zc:__cplusplus /utf-8 /wd4244 /wd4267)
    add_compile_definitions(
        _CRT_SECURE_NO_WARNINGS
        NOMINMAX
        _SILENCE_CXX20_OLD_SHARED_PTR_ATOMIC_SUPPORT_DEPRECATION_WARNING)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

add_subdirectory(libs/lunar_core)
add_subdirectory(libs/lunar_gpu)
add_subdirectory(libs/lunar_io_aep)
add_subdirectory(apps/lunar_cli)

find_package(Qt6 6.8 QUIET COMPONENTS Widgets)
option(LUNAR_BUILD_STUDIO "Build the LunarEditor Qt workspace" ${Qt6Widgets_FOUND})
if(LUNAR_BUILD_STUDIO)
    if(NOT TARGET Qt6::Widgets)
        find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
    endif()
    add_subdirectory(apps/lunar_studio)
endif()

if(BUILD_TESTING)
    add_subdirectory(tests/unit)
    add_subdirectory(tests/golden)
endif()
