cmake_minimum_required(VERSION 3.16)

# 外设组件发现也属于板目录；USB/4G 板不得把依赖注入其他型号。
file(READ "${CMAKE_CURRENT_LIST_DIR}/main/boards/adapters.json" XIAOKE_ADAPTERS)
string(JSON XIAOKE_BOARD_DIR ERROR_VARIABLE XIAOKE_BOARD_ERROR
    GET "${XIAOKE_ADAPTERS}" "${XIAOKE_BOARD_NAME}" directory)
if(XIAOKE_BOARD_ERROR OR NOT XIAOKE_BOARD_DIR MATCHES "^[a-zA-Z0-9_./-]+$" OR
   XIAOKE_BOARD_DIR MATCHES "[.][.]")
    message(FATAL_ERROR "Select a real Base adapter using scripts/build_board.py")
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/main/boards/${XIAOKE_BOARD_DIR}/components.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/main/boards/${XIAOKE_BOARD_DIR}/components.cmake")
endif()

# P4 的协处理器网络仅在相应目标参与组件发现，避免无 Wi-Fi 芯片的
# Kconfig 默认值或整库链接污染 S3/C3/C5/C6 的原生网络构建。
if(IDF_TARGET STREQUAL "esp32p4")
    list(APPEND EXTRA_COMPONENT_DIRS
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_hosted"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_wifi_remote"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_ek79007"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_jd9365"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_ili9881c"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_hx8394"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_st7703"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_st7701"
        "${CMAKE_CURRENT_LIST_DIR}/optional_components/esp_lcd_touch_st7123")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)

# 与小智推荐的 release/v6.1 同步；具体提交由 contracts/sdk-lock.json 固定。
if(DEFINED IDF_VERSION_MAJOR)
    if(NOT IDF_VERSION_MAJOR EQUAL 6 OR
       (DEFINED IDF_VERSION_MINOR AND NOT IDF_VERSION_MINOR EQUAL 1))
        message(FATAL_ERROR "xiaoke-esp32-launcher requires the locked ESP-IDF release/v6.1")
    endif()
endif()
execute_process(COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" "${CMAKE_CURRENT_LIST_DIR}/contracts/sdk.py"
    "$ENV{IDF_PATH}" RESULT_VARIABLE XIAOKE_SDK_RESULT)
if(NOT XIAOKE_SDK_RESULT EQUAL 0)
    message(FATAL_ERROR "Activate the SDK commit in contracts/sdk-lock.json")
endif()

idf_build_set_property(XIAOKE_BOARD_NAME "${XIAOKE_BOARD_NAME}")
if(NOT XIAOKE_PARTITION_CSV)
    set(XIAOKE_PARTITION_CSV "${CMAKE_CURRENT_LIST_DIR}/partitions.csv")
endif()
file(SHA256 "${XIAOKE_PARTITION_CSV}" XIAOKE_LAYOUT_ID)
set(PARTITION_TABLE_CUSTOM_FILENAME "${XIAOKE_PARTITION_CSV}")
if(NOT PROJECT_VER)
    set(PROJECT_VER "1.3.40")
endif()

set(XIAOKE_OTA_IMAGE_IDENTITY "1" CACHE STRING "Launcher OTA image identity (1: transition, 2: launcher code)")
if(XIAOKE_OTA_IMAGE_IDENTITY STREQUAL "1")
    # The transition image must be accepted by the already-installed updater.
    project(xiaoke_esp32_core)
elseif(XIAOKE_OTA_IMAGE_IDENTITY STREQUAL "2")
    project(xiaoke_esp32_launcher)
else()
    message(FATAL_ERROR "Invalid Launcher OTA image identity")
endif()
# Keep the existing factory reserve without discarding UI or language assets.
if(CONFIG_ESPTOOLPY_FLASHSIZE_4MB OR CONFIG_IDF_TARGET_ESP32P4 OR CONFIG_IDF_TARGET_ESP32S31)
    get_target_property(xiaoke_link_options ${CMAKE_PROJECT_NAME}.elf LINK_OPTIONS)
    list(REMOVE_ITEM xiaoke_link_options "-fno-lto")
    set_property(TARGET ${CMAKE_PROJECT_NAME}.elf PROPERTY LINK_OPTIONS "${xiaoke_link_options}")
    target_link_options(${CMAKE_PROJECT_NAME}.elf PRIVATE -flto=1 -fuse-linker-plugin)
endif()
