cmake_minimum_required(VERSION 3.22)
set(IDF_TARGET esp32s31)
set(SKILLS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/metalio/tools/firmware-pocket-skill/metalio-plus-firmware/skills")
set(BOARD "${SKILLS}/firmware-build/assets/plus-app-base")
set(EXTRA_COMPONENT_DIRS "${BOARD}/components" "${SKILLS}/font-support/components")
set(PLUS_APP_WAKE_MAGIC 0x45564E52)
# ESP-NETIF's bridge support requires the Ethernet headers even on Wi-Fi only builds.
set(COMPONENTS main esp_eth)
set(SDKCONFIG_DEFAULTS "${BOARD}/sdkconfig.defaults;sdkconfig.defaults")
if(EVENER_EDITION_CHECK AND (NOT EVENER_TRIAL OR EVENER_HOME OR EVENER_READING_CHECK OR EVENER_SOUND_TRIAL OR NOT EDITION_NODE))
    message(FATAL_ERROR "Edition check requires an isolated one-boot trial and an Edition host")
endif()
if(EVENER_HOME AND (EVENER_TRIAL OR EVENER_SOUND_TRIAL OR EVENER_READING_CHECK))
    message(FATAL_ERROR "Persistent Home cannot run with diagnostic firmware flags")
endif()
if(EVENER_TRIAL OR EVENER_HOME)
    # The installed loader uses PMA 7 for flash. The v6.1 tag changes that
    # entry while executing from flash, which locks up Core 0 before app_main.
    file(SHA256 "$ENV{IDF_PATH}/components/esp_hw_support/port/esp32s31/cpu_region_protect.c" s31_startup)
    if(NOT s31_startup STREQUAL "b6102331ca90d08c427c62f1f190332aaeee896be049ae7fc4ff91ffcac8b5cc")
        message(FATAL_ERROR "CrossPoint trials need the ESP32-S31 memory setup from ESP-IDF 94639ab7251. See trial/README.md.")
    endif()
    list(APPEND SDKCONFIG_DEFAULTS "trial/sdkconfig.defaults")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
if(EVENER_TRIAL OR EVENER_HOME)
    # CrossPoint may rearm only images that leave rollback pending.
    git_describe(trial_revision "${CMAKE_CURRENT_LIST_DIR}")
    if(EVENER_HOME)
        set(PROJECT_VER "home-${trial_revision}")
    else()
        set(PROJECT_VER "trial-${trial_revision}")
    endif()
endif()
project(metalio_agent)

if(EVENER_TRIAL OR EVENER_HOME)
    if(NOT CONFIG_PARTITION_TABLE_FILENAME STREQUAL "trial/crosspoint.csv" OR
       NOT CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE OR CONFIG_NVS_BDL_STACK OR
       NOT CONFIG_BOOTLOADER_REGION_PROTECTION_ENABLE OR NOT CONFIG_ESP_SYSTEM_MEMPROT_PMP OR
       CONFIG_ML_OTA_ROLLBACK OR CONFIG_ESP_WIFI_NVS_ENABLED OR
       CONFIG_ESP_PHY_CALIBRATION_AND_DATA_STORAGE)
        message(FATAL_ERROR "Unsafe trial configuration. Use a fresh trial build directory.")
    endif()
    idf_component_get_property(app_lib main COMPONENT_LIB)
    if(EVENER_HOME)
        target_compile_definitions(${app_lib} PRIVATE EVENER_HOME)
    else()
        target_compile_definitions(${app_lib} PRIVATE EVENER_TRIAL)
    endif()
    if(EVENER_EDITION_CHECK)
        target_compile_definitions(${app_lib} PRIVATE EVENER_EDITION_CHECK)
    endif()
    if(EVENER_READING_CHECK)
        target_compile_definitions(${app_lib} PRIVATE EVENER_READING_CHECK)
    endif()
    if(EVENER_TRANSFER_CHECK)
        if(NOT EVENER_TRIAL OR NOT EVENER_READING_CHECK OR EVENER_SOUND_TRIAL)
            message(FATAL_ERROR "Transfer check needs a dedicated one-boot reading trial")
        endif()
        target_compile_definitions(${app_lib} PRIVATE EVENER_TRANSFER_CHECK)
    endif()
    if(EVENER_SOUND_TRIAL)
        target_compile_definitions(${app_lib} PRIVATE EVENER_SOUND_TRIAL)
    endif()
    # The matching S31 HAL takes the LCD group ID for both clock calls.
    # Port the pinned driver in the build tree, keeping the submodule clean.
    idf_component_get_property(panel_dir epdiy COMPONENT_DIR)
    idf_component_get_property(panel_lib epdiy COMPONENT_LIB)
    function(panel_source source patch_file output)
        set(driver "${panel_dir}/${source}")
        set(panel_patch "${PROJECT_SOURCE_DIR}/${patch_file}")
        set(ported_driver "${CMAKE_CURRENT_BINARY_DIR}/${output}.c")
        add_custom_command(OUTPUT "${ported_driver}"
            COMMAND patch -s -i "${panel_patch}" -o "${ported_driver}" "${driver}"
            DEPENDS "${driver}" "${panel_patch}" VERBATIM)
        add_custom_target(${output}_source DEPENDS "${ported_driver}")
        add_dependencies(${panel_lib} ${output}_source)
        set_source_files_properties("${driver}" TARGET_DIRECTORY ${panel_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
        target_sources(${panel_lib} PRIVATE "${ported_driver}")
    endfunction()
    panel_source(output_lcd/lcd_driver.c trial/lcd-group.patch trial_lcd_driver)
    panel_source(waveforms/my_waveform.c main/ink.patch plus_waveform)
    # ESP-IDF's generated flash targets point at app0, which holds CrossPoint.
    add_custom_target(trial_offline_only
        COMMAND ${CMAKE_COMMAND} -E echo "Trial builds are offline only. Preserve CrossPoint in app0."
        COMMAND ${CMAKE_COMMAND} -E false VERBATIM)
    foreach(target flash app-flash bootloader-flash partition-table-flash otadata-flash
                   encrypted-flash encrypted-app-flash encrypted-bootloader-flash
                   encrypted-partition-table-flash encrypted-otadata-flash erase-flash dfu-flash)
        if(TARGET ${target})
            add_dependencies(${target} trial_offline_only)
        endif()
    endforeach()
elseif(CONFIG_NVS_BDL_STACK OR CONFIG_PARTITION_TABLE_FILENAME STREQUAL "trial/crosspoint.csv")
    message(FATAL_ERROR "Keep trial and regular builds in separate directories.")
endif()

# Keep frontlight control and automatic standby under the same hardware
# gates as the power key. Build the local extension against the pinned HAL.
idf_component_get_property(hal_dir plus_hal COMPONENT_DIR)
idf_component_get_property(hal_lib plus_hal COMPONENT_LIB)
if(EVENER_READING_CHECK)
    target_compile_definitions(${hal_lib} PRIVATE EVENER_READING_CHECK)
endif()
set(hal_source "${hal_dir}/plus_hal.cc")
set(hal_patch "${PROJECT_SOURCE_DIR}/main/plus-settings.patch")
set(hal_settings "${CMAKE_CURRENT_BINARY_DIR}/plus_hal_settings.cc")
add_custom_command(OUTPUT "${hal_settings}"
    COMMAND patch -s -i "${hal_patch}" -o "${hal_settings}" "${hal_source}"
    DEPENDS "${hal_source}" "${hal_patch}" VERBATIM)
add_custom_target(plus_hal_settings_source DEPENDS "${hal_settings}")
add_dependencies(${hal_lib} plus_hal_settings_source)
set_source_files_properties("${hal_source}" TARGET_DIRECTORY ${hal_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
target_sources(${hal_lib} PRIVATE "${hal_settings}")
target_include_directories(${hal_lib} PRIVATE "${hal_dir}" "${PROJECT_SOURCE_DIR}/main")

# MicroLink also writes the peer cache asynchronously, outside microlink_init.
# Fence only this source file's writes while the panel and I²C bus are idle.
idf_component_get_property(ml_dir camm2325__microlink COMPONENT_DIR)
idf_component_get_property(ml_lib camm2325__microlink COMPONENT_LIB)
set_source_files_properties("${ml_dir}/src/ml_peer_nvs.c" TARGET_DIRECTORY ${ml_lib}
    PROPERTIES COMPILE_DEFINITIONS "nvs_set_blob=evener_cache_peers")

if(NOT CONFIG_MBEDTLS_HAVE_TIME_DATE OR NOT CONFIG_ML_CTRL_TLS OR
   NOT CONFIG_ML_CTRL_TLS_VERIFY_CERT OR NOT CONFIG_ML_DERP_VERIFY_CERT OR
   NOT CONFIG_ML_PACKET_FILTER_ENFORCE)
    message(FATAL_ERROR "Evener requires TLS with certificate and date checks and tailnet packet filtering. Check sdkconfig against sdkconfig.defaults.")
endif()

# Extend the pinned MicroLink component in the build tree. The coordinator
# supplies current ownership and the manager supplies installed peer identities.
set(drop_dir "${PROJECT_SOURCE_DIR}/main/microlink")
target_sources(${ml_lib} PRIVATE "${drop_dir}/taildrop.cc")
if(EVENER_TRANSFER_CHECK AND EVENER_TRIAL)
    target_compile_definitions(${ml_lib} PRIVATE EVENER_TRANSFER_CHECK)
endif()
target_include_directories(${ml_lib} PRIVATE "${drop_dir}" "${ml_dir}/src")
foreach(unit ml_coord ml_wg_mgr)
    set(source "${ml_dir}/src/${unit}.c")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/taildrop_${unit}.c")
    configure_file("${source}" "${CMAKE_CURRENT_BINARY_DIR}/${unit}.c" @ONLY NEWLINE_STYLE LF)
    add_custom_command(OUTPUT "${output}"
        COMMAND patch -s -i "${drop_dir}/${unit}.patch" -o "${output}" "${CMAKE_CURRENT_BINARY_DIR}/${unit}.c"
        DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/${unit}.c" "${drop_dir}/${unit}.patch" VERBATIM)
    add_custom_target(taildrop_${unit} DEPENDS "${output}")
    add_dependencies(${ml_lib} taildrop_${unit})
    set_source_files_properties("${source}" TARGET_DIRECTORY ${ml_lib} PROPERTIES HEADER_FILE_ONLY TRUE)
    if(unit STREQUAL "ml_coord" OR NOT EDITION_NODE)
        target_sources(${ml_lib} PRIVATE "${output}")
    endif()
endforeach()

# One firmware, two independent services. Keep both in the bounded peer table
# so switching readers does not require disconnecting and rebuilding the tunnel.
if(EDITION_NODE)
    execute_process(COMMAND python3 -B "${PROJECT_SOURCE_DIR}/tools/edition_peer.py" "${EDITION_NODE}"
        OUTPUT_VARIABLE peer OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    list(GET peer 0 edition_host)
    list(GET peer 1 edition_site)
    idf_component_get_property(app_lib main COMPONENT_LIB)
    target_compile_definitions(${app_lib} PRIVATE EDITION_HOST="${edition_host}" EDITION_SITE="${edition_site}")
    set(manager "${CMAKE_CURRENT_BINARY_DIR}/taildrop_ml_wg_mgr.c")
    set(peer_patch "${PROJECT_SOURCE_DIR}/main/edition-peers.patch")
    set(patched "${CMAKE_CURRENT_BINARY_DIR}/edition_wg_mgr.c")
    add_custom_command(OUTPUT "${patched}"
        COMMAND patch -s -i "${peer_patch}" -o "${patched}" "${manager}"
        DEPENDS "${manager}" "${peer_patch}" VERBATIM)
    add_custom_target(edition_peers DEPENDS "${patched}")
    add_dependencies(${ml_lib} edition_peers)
    target_sources(${ml_lib} PRIVATE "${patched}")
    target_compile_definitions(${ml_lib} PRIVATE EDITION_HOST="${edition_host}")
endif()
