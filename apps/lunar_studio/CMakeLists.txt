add_library(lunar_studio_workspace OBJECT
    ui/theme.cpp
    ui/icons.cpp
    workspace/workspace.cpp
    workspace/session.cpp
    workspace/effect_controls.cpp
    workspace/project_panel.cpp
    workspace/right_panels.cpp
    widgets/preview.cpp
    widgets/timeline_widget.hpp
    widgets/timeline.cpp
    widgets/timeline_panel.cpp
    widgets/graph_editor.cpp
    widgets/scrubbable_number_edit.cpp
    widgets/viewport.cpp
)
target_link_libraries(lunar_studio_workspace PUBLIC Qt6::Widgets lunar_core lunar_gpu)
target_compile_definitions(lunar_studio_workspace PRIVATE
    LUNAR_SHADER_DIR="${PROJECT_SOURCE_DIR}/shaders")
set_target_properties(lunar_studio_workspace PROPERTIES AUTOMOC ON)

set(effect_dir "${PROJECT_SOURCE_DIR}/shaders/fx")
file(GLOB effect_descriptors CONFIGURE_DEPENDS "${effect_dir}/*.meta.json")
qt_add_resources(lunar_studio_workspace "studio_effect_catalog"
    PREFIX "/effects" BASE "${effect_dir}" FILES ${effect_descriptors})

set(lunar_studio_sources main.cpp)
if(WIN32 AND EXISTS "${PROJECT_SOURCE_DIR}/packaging/windows/lunar_studio.rc")
    list(APPEND lunar_studio_sources "${PROJECT_SOURCE_DIR}/packaging/windows/lunar_studio.rc")
endif()
add_executable(lunar_studio ${lunar_studio_sources})
if(WIN32)
    set_target_properties(lunar_studio PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(lunar_studio PRIVATE lunar_studio_workspace)

if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    add_executable(lunar_studio_test studio_test.cpp)
    target_link_libraries(lunar_studio_test PRIVATE lunar_studio_workspace Qt6::Test)
    set_target_properties(lunar_studio_test PROPERTIES AUTOMOC ON)
    add_test(NAME lunar_studio.behavior COMMAND lunar_studio_test)
    add_executable(lunar_studio_graph_test studio_graph_test.cpp)
    target_link_libraries(lunar_studio_graph_test PRIVATE lunar_studio_workspace Qt6::Test)
    set_target_properties(lunar_studio_graph_test PROPERTIES AUTOMOC ON)
    add_test(NAME lunar_studio.graph COMMAND lunar_studio_graph_test)
    add_test(NAME lunar_studio.screenshot
        COMMAND ${CMAKE_COMMAND}
            "-DLUNAR_STUDIO_EXECUTABLE=$<TARGET_FILE:lunar_studio>"
            "-DLUNAR_STUDIO_TEST=$<TARGET_FILE:lunar_studio_test>"
            "-DLUNAR_STUDIO_SCREENSHOT=${CMAKE_CURRENT_BINARY_DIR}/studio-smoke.png"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/studio_screenshot_check.cmake")
    set_tests_properties(lunar_studio.behavior lunar_studio.graph lunar_studio.screenshot PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1"
        TIMEOUT 30)
endif()
