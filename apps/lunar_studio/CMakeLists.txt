add_executable(lunar_studio
    main.cpp
    workspace/workspace.cpp
    widgets/preview.cpp
    widgets/timeline.cpp
)
target_link_libraries(lunar_studio PRIVATE Qt6::Widgets)

if(BUILD_TESTING)
    add_test(NAME lunar_studio.screenshot
        COMMAND ${CMAKE_COMMAND}
            "-DLUNAR_STUDIO_EXECUTABLE=$<TARGET_FILE:lunar_studio>"
            "-DLUNAR_STUDIO_SCREENSHOT=${CMAKE_CURRENT_BINARY_DIR}/studio-smoke.png"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/studio_screenshot_check.cmake")
    set_tests_properties(lunar_studio.screenshot PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1"
        TIMEOUT 30)
endif()
