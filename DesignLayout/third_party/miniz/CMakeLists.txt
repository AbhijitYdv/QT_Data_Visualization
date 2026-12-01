# miniz 3.0.2 (https://github.com/richgel999/miniz), MIT licence - see LICENSE.
# Unmodified amalgamated release files; used by the exporter to write zip files.
enable_language(C)

add_library(miniz STATIC miniz.c miniz.h)
target_include_directories(miniz PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# Only the zip writer/reader and deflate are used.
target_compile_definitions(miniz PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)
# Third-party code: don't flood the build log with its warnings.
if (MSVC)
    target_compile_options(miniz PRIVATE /w)
else()
    target_compile_options(miniz PRIVATE -w)
endif()
