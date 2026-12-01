find_package(Qt6 REQUIRED COMPONENTS Test Gui)

qt_add_executable(tst_columnstats tst_columnstats.cpp)
target_link_libraries(tst_columnstats PRIVATE columnstats Qt6::Test Qt6::Gui)
add_test(NAME tst_columnstats COMMAND tst_columnstats)
