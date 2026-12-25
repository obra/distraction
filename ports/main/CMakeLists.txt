get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
set(shared "${root}/main")
set(wifi "${root}/vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills/pocket-integration/assets/wifi-standard")
idf_component_register(
    SRCS "device.cc" "desk.cc" "volume.cc" "link.cc" "board.cc" "${shared}/markdown.cc" "${root}/vendor/md4c/src/md4c.c" "folio.cc" "${shared}/tunnel.cc" "${shared}/taildrop.cc" "${shared}/generated/railway.cc"
         "${shared}/generated/reading.cc" "${shared}/books/codec.c" "${root}/vendor/qr/c/qrcodegen.c"
         "${shared}/archive.cc" "${shared}/edition.cc" "${shared}/edition_sync.cc"
         "${shared}/reader.cc" "${shared}/pairing.cc" "${shared}/wire.cc" "${shared}/network.cc"
         "${root}/tools/draft.cc"
    INCLUDE_DIRS "." "${root}/vendor/md4c/src" "${shared}" "${shared}/books" "${root}/tools" "${root}/vendor/qr/c" "${wifi}"
    PRIV_REQUIRES app_update
    REQUIRES freeink-sdk fatfs sdmmc esp_driver_gpio esp_driver_spi esp_driver_sdspi esp_driver_i2c
             esp_adc esp_timer esp_hw_support nvs_flash plus_font esp_wifi esp_event esp_netif
             lwip mbedtls camm2325__microlink espressif__cjson espressif__libsodium)
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u evener_font_license")
