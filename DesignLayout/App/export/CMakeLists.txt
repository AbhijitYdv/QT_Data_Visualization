# Export: writes the dashboard's export files (per-card PNGs now; zip and PDF next).
#  exporter - no UI; the app links it and QML reaches it as `exporter`.

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

qt_add_library(exporter STATIC
    exporter.h exporter.cpp
)
target_include_directories(exporter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(exporter PUBLIC cxx_std_17)
target_link_libraries(exporter PUBLIC Qt6::Core Qt6::Gui)

option(BUILD_EXPORT_TESTS "Build the export tests (run them with ctest)" ON)
if (BUILD_EXPORT_TESTS)
    add_subdirectory(tests)
endif()
