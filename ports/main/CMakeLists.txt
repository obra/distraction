get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(shared "${root}/main")
if(IDF_TARGET STREQUAL "esp32s3")
    set(books "home.cc" "settings.cc" "newspaper.cc" "books.cc" "${shared}/books/type.cc" "${shared}/books/epub.cc" "${shared}/books/library.cc" "${shared}/books/catalog.cc"
              "${shared}/books/layout.cc" "${shared}/books/pictures.cc" "${shared}/books/images.c" "${root}/vendor/pugixml/src/pugixml.cpp"
              "${shared}/packed.cc" "${shared}/generated/a4.cc")
else()
    set(books "volume.cc" "${shared}/generated/reading.cc")
endif()
set(wifi "${root}/vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/wifi-standard")
idf_component_register(
    SRCS "device.cc" "desk.cc" "link.cc" "board.cc" "${shared}/markdown.cc" "${root}/vendor/md4c/src/md4c.c" "folio.cc" "${shared}/tunnel.cc" "${shared}/taildrop.cc" "${shared}/generated/railway.cc"
         ${books} "${shared}/books/codec.c" "${root}/vendor/qr/c/qrcodegen.c"
         "${shared}/archive.cc" "${shared}/edition.cc" "${shared}/edition_sync.cc"
         "${shared}/reader.cc" "${shared}/pairing.cc" "${shared}/wire.cc" "${shared}/network.cc"
         "${root}/tools/draft.cc"
    INCLUDE_DIRS "." "${root}/vendor/md4c/src" "${shared}" "${shared}/books" "${root}/tools" "${root}/vendor/qr/c" "${wifi}"
    PRIV_REQUIRES app_update esp_hal_usb
    REQUIRES freeink-sdk fatfs sdmmc esp_driver_gpio esp_driver_spi esp_driver_sdspi esp_driver_i2c
             esp_adc esp_timer esp_hw_support nvs_flash plus_font esp_wifi esp_event esp_netif
             lwip mbedtls camm2325__microlink espressif__cjson espressif__libsodium)
if(IDF_TARGET STREQUAL "esp32s3")
    set(BOOK_OUTLINES_ONLY ON)
    add_subdirectory("${shared}/books/fonts" book_type)
    target_link_libraries(${COMPONENT_LIB} PRIVATE book_type)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${root}/vendor/pugixml/src")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PUGIXML_NO_XPATH EVENER_PACKED_ASSETS)
endif()
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u evener_font_license")
