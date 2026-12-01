find_package(Qt6 REQUIRED COMPONENTS Test Gui)

qt_add_executable(tst_exporter tst_exporter.cpp)
target_link_libraries(tst_exporter PRIVATE exporter miniz Qt6::Test Qt6::Gui)
add_test(NAME tst_exporter COMMAND tst_exporter)
# The PDF tests need fonts (a QGuiApplication) but no window.
set_tests_properties(tst_exporter PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
