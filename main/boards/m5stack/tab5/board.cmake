set(BOARD_EXTRA_SRCS "boards/common/dsi_board.cpp")
list(APPEND BOARD_REQUIRES esp_hosted esp_wifi_remote esp_lcd_ili9881c esp_lcd_touch_gt911 esp_lcd_touch_st7123)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
