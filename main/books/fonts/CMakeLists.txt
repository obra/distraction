cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(book_type C)
endif()
set(ft "${CMAKE_CURRENT_SOURCE_DIR}/../../../vendor/freetype")
set(modules base/ftbase base/ftbitmap base/ftdebug base/ftinit base/ftsystem base/ftmm base/ftsynth
    truetype/truetype sfnt/sfnt smooth/smooth cff/cff psaux/psaux psnames/psnames pshinter/pshinter)
add_library(book_type STATIC)
foreach(unit IN LISTS modules)
    target_sources(book_type PRIVATE "${ft}/src/${unit}.c")
endforeach()
target_include_directories(book_type PUBLIC "${ft}/include" PRIVATE .)
target_compile_definitions(book_type PRIVATE FT2_BUILD_LIBRARY
    FT_CONFIG_MODULES_H="reader_modules.h" FT_CONFIG_OPTIONS_H="reader_options.h")
