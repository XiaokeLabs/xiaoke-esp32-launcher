set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp" "boards/common/touch_spi_board.cpp")
list(APPEND BOARD_REQUIRES esp_lcd_ili9341 esp_lcd_touch_cst816s)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
