find_package(glm CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(lunar_core STATIC
    src/bezier.cpp
    src/command_stack.cpp
    src/document.cpp
    src/entity_id.cpp
    src/evaluator.cpp
    src/graph_curve.cpp
    src/project_json.cpp
    src/time.cpp
    src/validate.cpp)

target_include_directories(lunar_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(lunar_core PUBLIC cxx_std_20)
target_link_libraries(lunar_core PUBLIC glm::glm nlohmann_json::nlohmann_json)
