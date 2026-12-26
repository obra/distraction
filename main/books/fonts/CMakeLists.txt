cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(book_type C)
endif()
set(ft "${CMAKE_CURRENT_SOURCE_DIR}/../../../vendor/freetype")
set(modules base/ftbase base/ftbitmap base/ftdebug base/ftinit base/ftsystem base/ftmm base/ftsynth
    truetype/truetype sfnt/sfnt smooth/smooth cff/cff psaux/psaux pshinter/pshinter)
add_library(book_type STATIC)
if(BOOK_OUTLINES_ONLY)
    target_compile_definitions(book_type PRIVATE BOOK_OUTLINES_ONLY)
    # The pinned Metalio generator preserves the Adobe glyph-name mappings
    # while storing common name prefixes once per block.
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(encoder "${ft}/../metalio/tools/assets/compress_freetype_names.py")
    set(source "${ft}/src/psnames")
    set(names "${CMAKE_CURRENT_BINARY_DIR}/names")
    add_custom_command(OUTPUT "${names}/psnames.c" "${names}/psmodule.c" "${names}/pstables.h"
        COMMAND "${Python3_EXECUTABLE}" "${encoder}" --source-dir "${source}" --output-dir "${names}"
        DEPENDS "${encoder}" "${source}/psnames.c" "${source}/psmodule.c" "${source}/pstables.h"
        VERBATIM)
    target_sources(book_type PRIVATE "${names}/psnames.c")
    target_include_directories(book_type PRIVATE "${source}")
else()
    list(APPEND modules psnames/psnames)
endif()
foreach(unit IN LISTS modules)
    target_sources(book_type PRIVATE "${ft}/src/${unit}.c")
endforeach()
target_include_directories(book_type PUBLIC "${ft}/include" PRIVATE .)
target_compile_definitions(book_type PRIVATE FT2_BUILD_LIBRARY
    FT_CONFIG_MODULES_H="reader_modules.h" FT_CONFIG_OPTIONS_H="reader_options.h")
