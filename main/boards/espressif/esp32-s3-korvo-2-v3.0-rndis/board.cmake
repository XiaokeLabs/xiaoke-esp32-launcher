set(BOARD_EXTRA_SRCS "boards/common/spi_board.cpp" "network/rndis_network.cpp" "network/network_clock.cpp")
list(APPEND BOARD_REQUIRES esp_adc iot_usbh_rndis)

list(APPEND BOARD_EXTRA_SRCS "voice/audio.cpp")
list(APPEND BOARD_REQUIRES esp_codec_dev esp_driver_i2s)
list(APPEND BOARD_COMPILE_DEFINITIONS XIAOKE_VOICE_AUDIO=1)
