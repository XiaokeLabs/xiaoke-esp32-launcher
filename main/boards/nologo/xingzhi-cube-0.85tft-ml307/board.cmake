set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp")
list(APPEND BOARD_REQUIRES esp_lcd_nv3023)

list(APPEND BOARD_EXTRA_SRCS "network/ml307_network.cpp")
list(APPEND BOARD_REQUIRES esp_driver_uart tcp_transport)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
