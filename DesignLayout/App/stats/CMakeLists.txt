# Column statistics: five-number summary, count and missing values per column.
#  columnstats - no QObject or UI; used by the PDF export (and later the data checker).

find_package(Qt6 REQUIRED COMPONENTS Core)

qt_add_library(columnstats STATIC
    columnstats.h columnstats.cpp
)
target_include_directories(columnstats PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(columnstats PUBLIC cxx_std_17)
target_link_libraries(columnstats PUBLIC Qt6::Core)

option(BUILD_COLUMNSTATS_TESTS "Build the column statistics tests (run them with ctest)" ON)
if (BUILD_COLUMNSTATS_TESTS)
    add_subdirectory(tests)
endif()
