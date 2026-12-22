idf_component_register(INCLUDE_DIRS "include" REQUIRES aosl lwip)
set(rtsa "${COMPONENT_PATH}/lib/xtensa/libagora-rtc-sdk.a")
# The static RTSA and AOSL archives refer to each other.
target_link_libraries(${COMPONENT_LIB} INTERFACE "${rtsa}" "${CMAKE_BINARY_DIR}/esp-idf/aosl/libaosl.a" "${rtsa}")
