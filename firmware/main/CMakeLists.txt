set(fw "${CMAKE_CURRENT_LIST_DIR}/..")
set(board_dir "${fw}/boards/${BRIDGE_BOARD}")
# IDF's early component-discovery script doesn't inherit project cache values.
if(BRIDGE_BOARD)
    include("${board_dir}/board.cmake")
    list(TRANSFORM board_sources PREPEND "${board_dir}/")
endif()
set(app_sources "../sender.c" "../network.c" "../wifi_setup.c" "../wifi_store.c" "../codec_input.c" "../viewer.c" ${board_sources})
if(BRIDGE_TOUCH_DIAG)
    if(NOT BRIDGE_BOARD STREQUAL "ad35-s3")
        message(FATAL_ERROR "Touch tracing requires AD35-S3")
    endif()
    list(APPEND app_sources "${board_dir}/touch_diag.c")
endif()
idf_component_register(SRCS ${app_sources}
    INCLUDE_DIRS ".." "../../build/private/${BRIDGE_BOARD}"
    PRIV_REQUIRES esp_netif esp_event esp_timer esp_wifi nvs_flash esp_partition esp_system lwip agora_rtc
                  espressif__esp_lvgl_port espressif__esp_codec_dev espressif__esp_jpeg
                  lvgl__lvgl)
idf_component_optional_requires(PRIVATE ${board_requirements})
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BRIDGE_BOARD_PROFILE="firmware/boards/${BRIDGE_BOARD}/board_profile.h" BRIDGE_RX_VIDEO=1)
if(BRIDGE_TOUCH_DIAG)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BRIDGE_TOUCH_DIAG=1)
endif()
if(BRIDGE_RX_PROBE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE BRIDGE_RX_PROBE=1)
endif()
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,-u,lwip_getaddrinfo" "-Wl,-u,lwip_freeaddrinfo")
