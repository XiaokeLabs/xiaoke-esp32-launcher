set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp" "boards/common/touch_spi_board.cpp")
list(APPEND BOARD_REQUIRES esp_lcd_st77916 esp_lcd_touch_cst816s)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)

if(BASE_BOARD_NAME STREQUAL "esp-vocat-v1.0")
  list(APPEND BOARD_REQUIRES esp_driver_usb_serial_jtag)
  list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_LAB_NATIVE_USB=1)
endif()
