
cmake_minimum_required(VERSION 3.21.1)

option(LINK_INSIGHT "Link Qt Insight Tracker library" ON)
option(BUILD_QDS_COMPONENTS "Build design studio components" ON)

project(DesignLayoutApp LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)
set(QML_IMPORT_PATH ${QT_QML_OUTPUT_DIRECTORY}
    CACHE STRING "Import paths for Qt Creator's code model"
    FORCE
)


find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Concurrent
    Gui
    Widgets
    Qml
    Quick
    QuickWidgets
    Charts
    Sql
    QuickTimeline
    ShaderTools
)
qt_standard_project_setup()
enable_testing()

add_subdirectory(App/parsers)        # dataparsers library (+ tests)
add_subdirectory(App/chartdata)      # chart calculations + table model (+ tests)
add_subdirectory(App/usmap)          # US map projection, outlines, lat/lon (+ tests)
add_subdirectory(App/plugins/)       # plugin API (+ tests)
add_subdirectory(App/export)         # export files: card PNGs, zip, PDF (+ tests)


qt_add_executable(${CMAKE_PROJECT_NAME}
    App/graphcontroller.h App/graphcontroller.cpp
        App/graphtable.h
        App/datasethistory.h App/datasethistory.cpp

)
qt_add_resources(${CMAKE_PROJECT_NAME} "configuration"
    PREFIX "/"
    FILES
        qtquickcontrols2.conf)

# App version (shown in the About dialog) and icons.
set(DATASCOPE_VERSION "1.0.0")
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    DATASCOPE_VERSION="${DATASCOPE_VERSION}")
qt_add_resources(${CMAKE_PROJECT_NAME} "appicon"
    PREFIX "/"
    FILES
        App/icons/datascope.png)
if (WIN32)
    # .exe icon in Explorer and the taskbar; no console window behind the app.
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE App/icons/datascope.rc)
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES WIN32_EXECUTABLE ON)
elseif (APPLE)
    # Used when the app is packaged as a .app bundle (macdeployqt).
    set(DATASCOPE_ICNS ${CMAKE_CURRENT_SOURCE_DIR}/App/icons/DataScope.icns)
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE ${DATASCOPE_ICNS})
    set_source_files_properties(${DATASCOPE_ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES MACOSX_BUNDLE_ICON_FILE DataScope.icns)
endif()

target_link_libraries(${CMAKE_PROJECT_NAME}
    PRIVATE
    dataparsers
    chartdata
    usmap
    pluginhost
    exporter
    Qt6::Concurrent
    Qt6::Widgets
    Qt6::QuickWidgets
    Qt6::Charts
)
add_subdirectory(plugins)            # chart plugins (after qt_add_executable)
include(qds)

if (BUILD_QDS_COMPONENTS)
    include(qmlcomponents OPTIONAL)
endif()

if (LINK_INSIGHT)
    include(insight OPTIONAL)
endif ()

include(GNUInstallDirs)
install(TARGETS ${CMAKE_PROJECT_NAME}
  BUNDLE DESTINATION .
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
