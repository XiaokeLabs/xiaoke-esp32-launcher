idf_component_register(SRCS "iot_usbh_rndis.c" "iot_usbh_rndis_descriptor.c"
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "priv_include"
                       REQUIRES esp_ringbuf iot_usbh_cdc iot_eth
                       )

target_compile_definitions(${COMPONENT_LIB} PRIVATE IOT_USBH_RNDIS_VER_MAJOR=0 IOT_USBH_RNDIS_VER_MINOR=5 IOT_USBH_RNDIS_VER_PATCH=2)
