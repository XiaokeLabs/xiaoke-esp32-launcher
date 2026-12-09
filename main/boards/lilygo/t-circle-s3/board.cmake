set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp" "boards/common/touch_spi_board.cpp")
list(APPEND BOARD_REQUIRES esp_lcd_gc9d01n esp_lcd_touch_cst816s esp_driver_pcnt)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
