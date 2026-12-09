set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp")

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)

list(APPEND BOARD_REQUIRES esp_lcd_touch_ft5x06 esp_lcd_touch_gt911)
list(APPEND BOARD_EXTRA_SRCS "boards/common/touch_input.cpp")
