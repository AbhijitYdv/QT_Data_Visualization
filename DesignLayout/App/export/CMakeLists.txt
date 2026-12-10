# Export: writes the dashboard's export files (per-card PNG zip and PDF).
#  exporter - no UI; the app links it and QML reaches it as `exporter`.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

# Vendored zip library (only built once, even if this file is added twice).
if (NOT TARGET miniz)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/miniz ${CMAKE_CURRENT_BINARY_DIR}/miniz)
endif()
# Column statistics for the PDF summary page.
if (NOT TARGET columnstats)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../stats ${CMAKE_CURRENT_BINARY_DIR}/stats)
endif()

qt_add_library(exporter STATIC
    exporter.h exporter.cpp
)
target_include_directories(exporter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(exporter PUBLIC cxx_std_17)
target_link_libraries(exporter PUBLIC Qt6::Core Qt6::Gui PRIVATE miniz columnstats)
if (EMSCRIPTEN)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    target_link_libraries(exporter PRIVATE Qt6::Widgets)
endif()

option(BUILD_EXPORT_TESTS "Build the export tests (run them with ctest)" ON)
if (BUILD_EXPORT_TESTS)
    add_subdirectory(tests)
endif()
