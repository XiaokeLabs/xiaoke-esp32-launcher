idf_component_register(SRC_DIRS "."
                       INCLUDE_DIRS "." "include"
                       PRIV_INCLUDE_DIRS "private_include"
                       PRIV_REQUIRES esp_ringbuf
                       REQUIRES usb)

target_compile_definitions(${COMPONENT_LIB} PRIVATE IOT_USBH_CDC_VER_MAJOR=3 IOT_USBH_CDC_VER_MINOR=1 IOT_USBH_CDC_VER_PATCH=1)
