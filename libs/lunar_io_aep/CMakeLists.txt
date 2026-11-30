find_package(pugixml CONFIG REQUIRED)

add_library(lunar_io_aep STATIC
    src/aep_parser.cpp
    src/effect_map.cpp
    src/import_report.cpp
    src/importer.cpp
    src/translator.cpp)
target_include_directories(lunar_io_aep PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_features(lunar_io_aep PUBLIC cxx_std_20)
target_link_libraries(lunar_io_aep PUBLIC lunar_core pugixml::pugixml)
