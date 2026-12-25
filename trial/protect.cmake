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
