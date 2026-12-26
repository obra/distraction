# FreeInk's IDF component exposes the panel drivers. The X4 also needs the
# hardware probe because the same model ships with several panel controllers.
idf_component_get_property(ink freeink-sdk COMPONENT_DIR)
idf_component_get_property(app main COMPONENT_LIB)
idf_component_get_property(display freeink-sdk COMPONENT_LIB)
target_link_libraries(${display} PRIVATE idf::nvs_flash)
target_compile_definitions(${display} PUBLIC EINK_DISPLAY_SINGLE_BUFFER_MODE=1)
if(IDF_TARGET STREQUAL "esp32c3")
    set(probe "${ink}/libs/hardware/XteinkDetect")
    set(source "${probe}/src/XteinkDetect.cpp")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" controller)
    # Only dual X3/X4 builds need the Arduino Wire fingerprint. Keep the
    # SPI display probe enabled and leave the pinned dependency untouched.
    string(REPLACE "#if !FREEINK_XTEINK_C3" "#if 1" controller "${controller}")
    set(generated "${CMAKE_CURRENT_BINARY_DIR}/x4_display.cpp")
    file(CONFIGURE OUTPUT "${generated}" CONTENT "@controller@" @ONLY)
    target_sources(${app} PRIVATE "${generated}")
    target_include_directories(${app} PRIVATE "${probe}/include")
elseif(IDF_TARGET STREQUAL "esp32s3")
    # Both rotation and Gray3 transition encoding visit a full page.
    set_source_files_properties("${ink}/libs/display/FreeInkDisplay/src/driver/Uc8279cA4Driver.cpp"
        TARGET_DIRECTORY ${display} PROPERTIES COMPILE_OPTIONS "-O3")
    set_source_files_properties("${CMAKE_CURRENT_LIST_DIR}/main/board.cc"
        TARGET_DIRECTORY ${app} PROPERTIES COMPILE_OPTIONS "-O3")
    target_include_directories(${app} PRIVATE
        "${ink}/libs/hardware/InputManager/src"
        "${ink}/libs/hardware/FrontlightManager/src")
endif()
# UcVcom unpacks a 32-bit NVS value into a trivially copyable four-byte
# struct. GCC diagnoses its default member initializers as nontrivial.
set_source_files_properties("${ink}/libs/display/FreeInkDisplay/src/driver/UcVcom.cpp"
    TARGET_DIRECTORY ${display} PROPERTIES COMPILE_OPTIONS "-Wno-error=class-memaccess")
