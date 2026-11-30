find_package(Dawn CONFIG REQUIRED)

add_library(lunar_gpu STATIC
    src/device.cpp
    src/shader_loader.cpp
    src/shader_module.cpp
    src/texture_pool.cpp)
target_include_directories(lunar_gpu PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(lunar_gpu PUBLIC cxx_std_20)
target_link_libraries(lunar_gpu PUBLIC dawn::webgpu_dawn)
