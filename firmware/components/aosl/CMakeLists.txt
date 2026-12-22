get_filename_component(AOSL_DIR "${CMAKE_CURRENT_LIST_DIR}/../../../build/aosl-source" ABSOLUTE)
set(CONFIG_PLATFORM "esp32-s3")
set(AOSL_DECLARE_PROJECT OFF)
include("${AOSL_DIR}/cmake/build.cmake")
idf_component_register(SRCS ${AOSL_ADD_SOURCES}
    INCLUDE_DIRS ${AOSL_ADD_INCLUDES_PUBLIC}
    PRIV_INCLUDE_DIRS ${AOSL_ADD_INCLUDES_PRIVATE}
    REQUIRES spi_flash lwip mbedtls freertos esp_netif)
target_compile_options(${COMPONENT_LIB} PRIVATE ${AOSL_ADD_OPTIONS} -Wno-error=format-truncation)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ${AOSL_ADD_DEFINITIONS})
