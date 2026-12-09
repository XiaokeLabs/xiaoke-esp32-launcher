set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp" "boards/common/touch_spi_board.cpp")
list(APPEND BOARD_REQUIRES esp_lcd_st77916 esp_lcd_touch_cst816s)
# 两个麦克风版本同时对应不同屏幕玻璃，Base 也必须选各自初始化表。
if(BASE_BOARD_NAME STREQUAL "taiji-pi-s3")
    list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_TAIJI_GLASS=1)
elseif(BASE_BOARD_NAME STREQUAL "taiji-pi-s3-pdm")
    list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_TAIJI_GLASS=2)
else()
    message(FATAL_ERROR "Unknown Taiji Pi display revision")
endif()

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
