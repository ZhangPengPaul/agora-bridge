get_filename_component(fw "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(sources "../display.c" "../microphone.c" "${fw}/codec_input.c")
set(headers ".." "${fw}")
set(deps esp_driver_spi esp_driver_gpio esp_driver_ledc esp_driver_i2c esp_driver_i2s
         esp_lcd efuse esp_timer esp_system espressif__esp_lcd_co5300
         espressif__esp_lcd_touch_cst9220 espressif__esp_lvgl_port espressif__esp_tinyusb
         espressif__esp_codec_dev lvgl__lvgl)
if(BRIDGE_SELF_TEST)
    list(APPEND sources "../self_test.c")
else()
    list(APPEND sources "${fw}/sender.c" "${fw}/viewer.c" "${fw}/network.c"
                        "${fw}/wifi_setup.c" "${fw}/wifi_store.c")
    list(APPEND headers "${fw}/../build/private/esp-mosaico")
    list(APPEND deps esp_netif esp_event esp_wifi nvs_flash esp_partition lwip
                     espressif__esp_jpeg)
endif()
idf_component_register(SRCS ${sources} INCLUDE_DIRS ${headers} PRIV_REQUIRES ${deps})
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    BRIDGE_BOARD_PROFILE="firmware/boards/esp-mosaico/board_profile.h" BRIDGE_RX_VIDEO=1)
if(NOT BRIDGE_SELF_TEST)
    idf_component_optional_requires(PRIVATE agora_rtc)
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,-u,lwip_getaddrinfo" "-Wl,-u,lwip_freeaddrinfo")
endif()
