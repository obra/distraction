idf_component_get_property(ml_dir camm2325__microlink COMPONENT_DIR)
idf_component_get_property(ml_lib camm2325__microlink COMPONENT_LIB)
if(CONFIG_IDF_TARGET_ESP32S31)
    # The Plus must hold the hardware lease when MicroLink writes the peer
    # cache asynchronously, outside microlink_init.
    set_source_files_properties("${ml_dir}/src/ml_peer_nvs.c" TARGET_DIRECTORY ${ml_lib}
        PROPERTIES COMPILE_DEFINITIONS "nvs_set_blob=evener_cache_peers")
else()
    idf_component_get_property(app_lib main COMPONENT_LIB)
    if(CONFIG_IDF_TARGET_ESP32C3)
        target_compile_definitions(${app_lib} PRIVATE POCKETLINK_DEVICE_NAME="distraction-x4")
    else()
        target_compile_definitions(${app_lib} PRIVATE POCKETLINK_DEVICE_NAME="distraction-a4")
    endif()
    set(wifi "${SKILLS}/pocket-integration/assets/wifi-standard")
    set(connection "${CMAKE_CURRENT_BINARY_DIR}/pocket_wifi_connection.cc")
    add_custom_command(OUTPUT "${connection}"
        COMMAND patch -s -i "${DISTRACTION_ROOT}/main/wifi-target.patch"
                -o "${connection}" "${wifi}/pocket_wifi_connection.cc"
        DEPENDS "${wifi}/pocket_wifi_connection.cc" "${DISTRACTION_ROOT}/main/wifi-target.patch" VERBATIM)
    add_custom_target(pocket_wifi_source DEPENDS "${connection}")
    add_dependencies(${app_lib} pocket_wifi_source)
    target_sources(${app_lib} PRIVATE "${connection}")
endif()

if(NOT CONFIG_MBEDTLS_HAVE_TIME_DATE OR NOT CONFIG_ML_CTRL_TLS OR
   NOT CONFIG_ML_CTRL_TLS_VERIFY_CERT OR NOT CONFIG_ML_DERP_VERIFY_CERT OR
   NOT CONFIG_ML_PACKET_FILTER_ENFORCE)
    message(FATAL_ERROR "Evener requires TLS with certificate and date checks and tailnet packet filtering. Check sdkconfig against sdkconfig.defaults.")
endif()

# Extend the pinned MicroLink component in the build tree. The coordinator
# supplies current ownership and the manager supplies installed peer identities.
set(drop_dir "${DISTRACTION_ROOT}/main/microlink")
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
    execute_process(COMMAND python3 -B "${DISTRACTION_ROOT}/tools/edition_peer.py" "${EDITION_NODE}"
        OUTPUT_VARIABLE peer OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    list(GET peer 0 edition_host)
    list(GET peer 1 edition_site)
    idf_component_get_property(app_lib main COMPONENT_LIB)
    target_compile_definitions(${app_lib} PRIVATE EDITION_HOST="${edition_host}" EDITION_SITE="${edition_site}")
    set(manager "${CMAKE_CURRENT_BINARY_DIR}/taildrop_ml_wg_mgr.c")
    set(peer_patch "${DISTRACTION_ROOT}/main/edition-peers.patch")
    set(patched "${CMAKE_CURRENT_BINARY_DIR}/edition_wg_mgr.c")
    add_custom_command(OUTPUT "${patched}"
        COMMAND patch -s -i "${peer_patch}" -o "${patched}" "${manager}"
        DEPENDS "${manager}" "${peer_patch}" VERBATIM)
    add_custom_target(edition_peers DEPENDS "${patched}")
    add_dependencies(${ml_lib} edition_peers)
    target_sources(${ml_lib} PRIVATE "${patched}")
    target_compile_definitions(${ml_lib} PRIVATE EDITION_HOST="${edition_host}")
    message(STATUS "Edition enabled on Home")
elseif(EEGO_A4_TRIAL AND NOT EEGO_A4_PANEL_CHECK AND NOT EEGO_A4_PICTURE_CHECK AND NOT EEGO_A4_OPTICS)
    message(WARNING "This A4 build omits Edition from Home, even with a saved pairing. "
                    "Set -DEDITION_NODE=<Tailscale node name> to include it.")
endif()
