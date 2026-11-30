find_package(Dawn CONFIG REQUIRED)

add_library(lunar_gpu STATIC
    src/cache_key.cpp
    src/device.cpp
    src/render_executor.cpp
    src/render_graph_compiler.cpp
    src/shader_loader.cpp
    src/shader_module.cpp
    src/texture_pool.cpp
    src/viewport.cpp
    src/xxhash64.cpp)
target_include_directories(lunar_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(lunar_gpu PUBLIC cxx_std_20)
target_link_libraries(lunar_gpu PUBLIC lunar_core dawn::webgpu_dawn)

if(APPLE)
    enable_language(OBJCXX)
    set_target_properties(lunar_gpu PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
    target_sources(lunar_gpu PRIVATE src/platform_macos.mm)
    set_source_files_properties(src/platform_macos.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    find_library(LUNAR_APPKIT AppKit REQUIRED)
    find_library(LUNAR_QUARTZCORE QuartzCore REQUIRED)
    target_link_libraries(lunar_gpu PRIVATE ${LUNAR_APPKIT} ${LUNAR_QUARTZCORE})
elseif(WIN32)
    target_sources(lunar_gpu PRIVATE src/platform_win32.cpp)
endif()
