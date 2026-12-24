set(WIFI "${SKILLS}/pocket-integration/assets/wifi-standard")
set(QR "${PROJECT_DIR}/vendor/qr/c")
if(DEFINED ENV{PLAYDATE_SOURCE})
    set(CHIRP "$ENV{PLAYDATE_SOURCE}/src")
else()
    set(CHIRP "${PROJECT_DIR}/../prime-radiant/evener-client-playdate/src")
endif()
# Expose only the decoder headers. The Playdate client supplies its own lwipopts.h.
set(CHIRP_HEADERS "${CMAKE_CURRENT_BINARY_DIR}/chirp")
set(CHIRP_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/chirp.c")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    foreach(header chirp.h pairing_protocol.h)
        configure_file("${CHIRP}/${header}" "${CHIRP_HEADERS}/${header}" COPYONLY)
    endforeach()
    add_custom_command(OUTPUT "${CHIRP_SOURCE}"
        COMMAND patch -s -i "${CMAKE_CURRENT_SOURCE_DIR}/chirp-erasure.patch"
                -o "${CHIRP_SOURCE}" "${CHIRP}/chirp.c"
        DEPENDS "${CHIRP}/chirp.c" "${CMAKE_CURRENT_SOURCE_DIR}/chirp-erasure.patch" VERBATIM)
endif()
set(WIFI_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/pocket_wifi_connection.cc")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    add_custom_command(OUTPUT "${WIFI_SOURCE}"
        COMMAND patch -s -i "${CMAKE_CURRENT_SOURCE_DIR}/wifi-target.patch"
                -o "${WIFI_SOURCE}" "${WIFI}/pocket_wifi_connection.cc"
        DEPENDS "${WIFI}/pocket_wifi_connection.cc" "${CMAKE_CURRENT_SOURCE_DIR}/wifi-target.patch" VERBATIM)
endif()
if(NOT EVENER_CARD_SQLITE)
    set(JAPANESE_FONT "../fonts/Japanese.ttf")
endif()
idf_component_register(
    SRCS "books/type.cc" "books/codec.c" "books/images.c" "books/layout.cc" "books/epub.cc" "books/library.cc"
         "generated/railway.cc" "../vendor/pugixml/src/pugixml.cpp"
         "edition.cc" "archive.cc" "edition_sync.cc" "main.cc" "pairing.cc" "wire.cc" "taildrop.cc" "reader.cc" "radio.cc" "tunnel.cc" "screen.cc" "panel.cc" "network.cc" "generated/body/font.cc" "generated/reading.cc"
         "markdown.cc" "../vendor/md4c/src/md4c.c" "setup_sound.cc" "microphone.cc" "../tools/draft.cc" "${CHIRP_SOURCE}" "${WIFI_SOURCE}" "${QR}/qrcodegen.c"
    INCLUDE_DIRS "." "${WIFI}" "${QR}"
    REQUIRES plus_hal plus_font esp_wifi esp_netif esp_event esp_timer nvs_flash
             app_update mbedtls lwip camm2325__microlink espressif__cjson espressif__libsodium
    PRIV_INCLUDE_DIRS "books" "../vendor/pugixml/src" "${CHIRP_HEADERS}" "${PROJECT_DIR}/vendor/metalio/main/boards" "../vendor/md4c/src"
    PRIV_REQUIRES fatfs esp_driver_gpio esp_driver_i2s esp_driver_uart
    EMBED_FILES "../fonts/Grotesk.ttf" "../fonts/Literata.ttf" "../fonts/Atkinson.ttf"
                ${JAPANESE_FONT} "assets/app_lockscreen.bin" "assets/app_deep_sleep.bin")
add_subdirectory(books/fonts)
target_link_libraries(${COMPONENT_LIB} PRIVATE book_type)
target_compile_definitions(${COMPONENT_LIB} PRIVATE PUGIXML_NO_XPATH)
# The panel driver references these after the main archive has been searched.
target_link_libraries(${COMPONENT_LIB} INTERFACE
    "-u _binary_app_lockscreen_bin_start" "-u _binary_app_deep_sleep_bin_start" "-u evener_font_license")


if(EVENER_CARD_SQLITE AND NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(sqlite "${EVENER_CARD_SQLITE}/sqlite3.c")
    file(SHA256 "${sqlite}" amalgamation)
    if(NOT amalgamation STREQUAL "c01235302fe80da901fb70c7622c39147e29d9f29b7f6eb746b23517f320c90d")
        message(FATAL_ERROR "Expected SQLite 3.46.0 amalgamation for the benchmark")
    endif()
    target_compile_definitions(${COMPONENT_LIB} PRIVATE EVENER_CARD_BENCH SQLITE_OS_OTHER=1
        SQLITE_THREADSAFE=0 SQLITE_OMIT_LOAD_EXTENSION SQLITE_OMIT_WAL SQLITE_TEMP_STORE=3)
    target_sources(${COMPONENT_LIB} PRIVATE "../trial/card_bench.cc" "../trial/card_sqlite.c" "${sqlite}")
    target_include_directories(${COMPONENT_LIB} PRIVATE "${EVENER_CARD_SQLITE}")
    set_source_files_properties("${sqlite}" PROPERTIES COMPILE_OPTIONS "-w")
endif()
