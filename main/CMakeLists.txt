# 构建身份来自 Core 自己的板级实现清单，Hub 不维护固定型号白名单。
# early expansion 也使用同一个选择，以便按板发现屏幕驱动依赖。
set(BOARD_REQUIRES "")
set(BOARD_EXTRA_SRCS "")
set(BOARD_COMPILE_DEFINITIONS "")
idf_build_get_property(BASE_BOARD_NAME XIAOKE_BOARD_NAME)
file(READ "${CMAKE_CURRENT_LIST_DIR}/boards/adapters.json" BOARD_ADAPTERS)
string(JSON BOARD_DIR ERROR_VARIABLE BOARD_ERROR GET "${BOARD_ADAPTERS}" "${BASE_BOARD_NAME}" directory)
if(BOARD_ERROR OR NOT BOARD_DIR MATCHES "^[a-zA-Z0-9_./-]+$" OR BOARD_DIR MATCHES "[.][.]")
    message(FATAL_ERROR "Select a real Base adapter using scripts/build_board.py")
endif()
string(JSON BOARD_KCONFIG GET "${BOARD_ADAPTERS}" "${BASE_BOARD_NAME}" kconfig)
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND NOT CONFIG_${BOARD_KCONFIG})
    message(FATAL_ERROR "Board identity and Kconfig differ; use scripts/build_board.py")
endif()
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD_DIR}/board.cmake")
    include("${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD_DIR}/board.cmake")
endif()
string(JSON BOARD_LCD_SPI_HOST ERROR_VARIABLE LCD_SPI_HOST_MISSING
       GET "${BOARD_ADAPTERS}" "${BASE_BOARD_NAME}" lcd_spi_host)
if(LCD_SPI_HOST_MISSING)
    set(BOARD_LCD_SPI_HOST SPI2_HOST)
elseif(NOT BOARD_LCD_SPI_HOST MATCHES "^SPI[23]_HOST$")
    message(FATAL_ERROR "Invalid LCD SPI host for ${BASE_BOARD_NAME}")
endif()
list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_LCD_SPI_HOST=${BOARD_LCD_SPI_HOST}")
# 按显示能力链接共用 DMA/面板生命周期；OLED 不引入这些传输代码。
if("boards/common/spi_board.cpp" IN_LIST BOARD_EXTRA_SRCS OR
   "boards/common/i80_board.cpp" IN_LIST BOARD_EXTRA_SRCS)
    list(APPEND BOARD_EXTRA_SRCS "boards/common/panel_board.cpp")
endif()
if("boards/common/touch_spi_board.cpp" IN_LIST BOARD_EXTRA_SRCS OR
   "boards/common/rgb_board.cpp" IN_LIST BOARD_EXTRA_SRCS OR
   "boards/common/dsi_board.cpp" IN_LIST BOARD_EXTRA_SRCS)
    list(APPEND BOARD_EXTRA_SRCS "boards/common/touch_input.cpp")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD_DIR}/port.json")
    message(FATAL_ERROR "Base board ${BASE_BOARD_NAME} has no exact screen/input/network contract (port.json)")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD_DIR}/board_config.h")
    message(FATAL_ERROR "Base board ${BASE_BOARD_NAME} has no board_config.h")
endif()

file(READ "${CMAKE_CURRENT_LIST_DIR}/boards/${BOARD_DIR}/port.json" BOARD_PORT)
foreach(FIELD width height round safe_inset_px monochrome driver)
    string(JSON SCREEN_${FIELD} ERROR_VARIABLE FIELD_MISSING
           GET "${BOARD_PORT}" screen_variants "${BASE_BOARD_NAME}" "${FIELD}")
    if(FIELD_MISSING)
        string(JSON SCREEN_${FIELD} ERROR_VARIABLE FIELD_MISSING GET "${BOARD_PORT}" screen "${FIELD}")
        if(FIELD_MISSING)
            if(FIELD STREQUAL "monochrome")
                unset(SCREEN_monochrome)
            else()
                set(SCREEN_${FIELD} 0)
            endif()
        endif()
    endif()
endforeach()
# Fold panel capabilities for the exact board so 4 MB targets do not link
# navigation branches for other display classes. Host previews can use any size.
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/ui/screen_profile.hpp" UI_SCREEN_BOUNDS
     REGEX "^#define XIAOKE_UI_(MEDIUM|LARGE)_(SHORT|LONG)_EDGE [0-9]+$")
foreach(BOUND IN LISTS UI_SCREEN_BOUNDS)
    if(BOUND MATCHES "^#define XIAOKE_UI_([A-Z_]+) ([0-9]+)$")
        set(UI_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
    endif()
endforeach()
set(UI_SHORT_EDGE "${SCREEN_width}")
if(SCREEN_height LESS SCREEN_width)
    set(UI_SHORT_EDGE "${SCREEN_height}")
endif()
if(UI_SHORT_EDGE LESS UI_MEDIUM_SHORT_EDGE)
    set(UI_SCREEN_CLASS 0)
elseif(UI_SHORT_EDGE LESS UI_LARGE_SHORT_EDGE)
    set(UI_SCREEN_CLASS 1)
else()
    set(UI_SCREEN_CLASS 2)
endif()
string(JSON UI_CLASS_OVERRIDE ERROR_VARIABLE UI_CLASS_MISSING GET "${BOARD_PORT}" screen class_override)
if(NOT UI_CLASS_MISSING)
    if(UI_CLASS_OVERRIDE STREQUAL "medium")
        set(UI_SCREEN_CLASS 1)
    else()
        message(FATAL_ERROR "Unsupported screen class override: ${UI_CLASS_OVERRIDE}")
    endif()
endif()
list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_UI_SCREEN_CLASS=${UI_SCREEN_CLASS}")
if(SCREEN_round)
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_ROUND_LAYOUT=1")
else()
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_ROUND_LAYOUT=0")
endif()
if(NOT DEFINED SCREEN_monochrome AND SCREEN_driver STREQUAL "ssd1306")
    set(SCREEN_monochrome ON)
endif()
if(UI_SCREEN_CLASS GREATER 0 AND NOT SCREEN_monochrome)
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_CARD_ARTWORK=1")
endif()
# Small flash and single-color panels enlarge the same complete Noto body face.
set(NATIVE_HEADING 0)
if(NOT SCREEN_monochrome AND NOT CONFIG_ESPTOOLPY_FLASHSIZE_4MB)
    if(SCREEN_round)
        if(SCREEN_width LESS SCREEN_height)
            set(SCREEN_height "${SCREEN_width}")
        endif()
        if(SCREEN_safe_inset_px LESS 3)
            set(SCREEN_safe_inset_px 3)
        endif()
        math(EXPR SCREEN_width "2 * (${SCREEN_height} / 2 - ${SCREEN_safe_inset_px})")
        math(EXPR SCREEN_height "${SCREEN_width} - 2 * (${SCREEN_height} * 9 / 100)")
    else()
        math(EXPR SCREEN_width "${SCREEN_width} - 2 * ${SCREEN_safe_inset_px}")
        math(EXPR SCREEN_height "${SCREEN_height} - 2 * ${SCREEN_safe_inset_px}")
    endif()
    if(SCREEN_width GREATER_EQUAL 600 AND SCREEN_height GREATER_EQUAL 700)
        set(NATIVE_HEADING 32)
    elseif(SCREEN_width GREATER_EQUAL 600 OR (SCREEN_width GREATER_EQUAL 480 AND SCREEN_height GREATER_EQUAL 480))
        set(NATIVE_HEADING 28)
    elseif(SCREEN_width GREATER_EQUAL 320 AND SCREEN_height GREATER_EQUAL 180)
        set(NATIVE_HEADING 22)
    elseif(SCREEN_width GREATER_EQUAL 112 AND SCREEN_height GREATER_EQUAL 120)
        set(NATIVE_HEADING 18)
    else()
        set(NATIVE_HEADING 12)
    endif()
endif()

message(STATUS "BOARD_DIR=${BOARD_DIR}")

# Physical names are board-owned build data, never inferred from a chip's GPIO0.
set(BUTTON_NAMES_FILE "${CMAKE_CURRENT_LIST_DIR}/../catalog/button-names.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${BUTTON_NAMES_FILE}")
file(READ "${BUTTON_NAMES_FILE}" BUTTON_NAMES)
foreach(ROLE confirm back previous next)
    string(JSON BUTTON_LABEL GET "${BUTTON_NAMES}" boards "${BASE_BOARD_NAME}" labels "${ROLE}")
    if(NOT BUTTON_LABEL MATCHES "^(BOOT|RST|PWR|Enter|Delete|knob)?$")
        message(FATAL_ERROR "Invalid physical button name for ${BASE_BOARD_NAME}/${ROLE}")
    endif()
    string(TOUPPER "${ROLE}" UPPER_ROLE)
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_${UPPER_ROLE}_KEY_NAME=\"${BUTTON_LABEL}\"")
endforeach()
foreach(FLAG dedicated_back voice_button selection_back)
    string(JSON BUTTON_FLAG GET "${BUTTON_NAMES}" boards "${BASE_BOARD_NAME}" "${FLAG}")
    if(BUTTON_FLAG)
        set(BUTTON_VALUE 1)
    else()
        set(BUTTON_VALUE 0)
    endif()
    string(TOUPPER "${FLAG}" UPPER_FLAG)
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_${UPPER_FLAG}=${BUTTON_VALUE}")
endforeach()

string(JSON BACK_DIRECTION GET "${BUTTON_NAMES}" boards "${BASE_BOARD_NAME}" back_direction)
list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_BACK_DIRECTION=${BACK_DIRECTION}")

set(WIFI_GESTURES_FILE "${CMAKE_CURRENT_LIST_DIR}/../catalog/wifi-startup-gestures.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WIFI_GESTURES_FILE}")
file(READ "${WIFI_GESTURES_FILE}" WIFI_GESTURES)
string(JSON WIFI_GESTURE ERROR_VARIABLE MISSING_WIFI_GESTURE GET "${WIFI_GESTURES}" boards "${BASE_BOARD_NAME}")
if(NOT MISSING_WIFI_GESTURE)
    if(NOT WIFI_GESTURE MATCHES "^(single|double|triple)$")
        message(FATAL_ERROR "Unknown Wi-Fi startup gesture for ${BASE_BOARD_NAME}")
    endif()
    string(TOUPPER "${WIFI_GESTURE}" WIFI_GESTURE)
    list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_WIFI_STARTUP_${WIFI_GESTURE}=1")
endif()
foreach(WIFI_OPTION startup_touch startup_next startup_previous startup_back startup_aux_triple voice_setup)
    string(JSON WIFI_OPTION_COUNT LENGTH "${WIFI_GESTURES}" ${WIFI_OPTION})
    if(WIFI_OPTION_COUNT GREATER 0)
        math(EXPR WIFI_OPTION_END "${WIFI_OPTION_COUNT} - 1")
        foreach(WIFI_INDEX RANGE ${WIFI_OPTION_END})
            string(JSON WIFI_BOARD GET "${WIFI_GESTURES}" ${WIFI_OPTION} ${WIFI_INDEX})
            if(WIFI_BOARD STREQUAL BASE_BOARD_NAME)
                string(TOUPPER "${WIFI_OPTION}" WIFI_OPTION_DEFINE)
                list(APPEND BOARD_COMPILE_DEFINITIONS "XIAOKE_WIFI_${WIFI_OPTION_DEFINE}=1")
                break()
            endif()
        endforeach()
    endif()
endforeach()

file(GLOB BOARD_SRCS
    "${CMAKE_CURRENT_SOURCE_DIR}/boards/${BOARD_DIR}/*.cc"
    "${CMAKE_CURRENT_SOURCE_DIR}/boards/${BOARD_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/boards/${BOARD_DIR}/*.c"
)

set(COMMON_BOARD_SRCS
    "boards/common/board.cc"
)

if(CONFIG_XIAOKE_LAB_DIAGNOSTICS)
    set(LAB_UI_SRCS "ui/manager_ui_lab.cpp")
endif()

# Firmware translations are generated per build directory; host previews use
# the checked-in multi-language source without mutating it during ESP builds.
set(XIAOKE_UI_LANGUAGE "en")
if(CONFIG_I18N_DEFAULT_LANG_ZH_CN)
    set(XIAOKE_UI_LANGUAGE "zh-CN")
elseif(CONFIG_I18N_DEFAULT_LANG_JA)
    set(XIAOKE_UI_LANGUAGE "ja")
elseif(CONFIG_I18N_DEFAULT_LANG_ZH_TW)
    set(XIAOKE_UI_LANGUAGE "zh-TW")
elseif(CONFIG_I18N_DEFAULT_LANG_KO)
    set(XIAOKE_UI_LANGUAGE "ko")
elseif(CONFIG_I18N_DEFAULT_LANG_DE)
    set(XIAOKE_UI_LANGUAGE "de")
elseif(CONFIG_I18N_DEFAULT_LANG_FR)
    set(XIAOKE_UI_LANGUAGE "fr")
elseif(CONFIG_I18N_DEFAULT_LANG_ES)
    set(XIAOKE_UI_LANGUAGE "es")
elseif(CONFIG_I18N_DEFAULT_LANG_PT_BR)
    set(XIAOKE_UI_LANGUAGE "pt-BR")
elseif(CONFIG_I18N_DEFAULT_LANG_RU)
    set(XIAOKE_UI_LANGUAGE "ru")
endif()
set(UI_I18N_SOURCE "i18n/i18n_strings.c")
set(UI_I18N_INCLUDE "i18n")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(UI_I18N_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/../i18n/scripts/gen_device_i18n.py")
    set(UI_I18N_LOCALES "${CMAKE_CURRENT_LIST_DIR}/../i18n/locales")
    set(UI_I18N_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/i18n")
    set(UI_I18N_SOURCE "${UI_I18N_INCLUDE}/i18n_strings.c")
    file(GLOB UI_I18N_INPUTS CONFIGURE_DEPENDS "${UI_I18N_LOCALES}/*.json")
    set(UI_I18N_OPTIONS "")
    if(CONFIG_ESPTOOLPY_FLASHSIZE_4MB)
        list(APPEND UI_I18N_OPTIONS --compact-keys)
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${UI_I18N_GENERATOR}" ${UI_I18N_INPUTS})
    execute_process(COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" "${UI_I18N_GENERATOR}"
        --locales "${UI_I18N_LOCALES}" --out-dir "${UI_I18N_INCLUDE}"
        --single-lang "${XIAOKE_UI_LANGUAGE}" ${UI_I18N_OPTIONS} RESULT_VARIABLE UI_I18N_RESULT)
    if(NOT UI_I18N_RESULT EQUAL 0)
        message(FATAL_ERROR "Cannot generate complete single-language firmware translations")
    endif()
endif()

# Generate only this bin's language scripts and its screen's heading atlas.
set(UI_FONT_INCLUDE "ui")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(UI_FONT_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/language-font")
    set(UI_FONT_GENERATOR "${CMAKE_CURRENT_LIST_DIR}/../scripts/generate_language_font.py")
    file(GLOB UI_FONT_INPUTS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/ui/fonts/*.json"
        "${CMAKE_CURRENT_LIST_DIR}/ui/fonts/*.hpp"
        "${CMAKE_CURRENT_LIST_DIR}/ui/fonts/device/*.bin")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${UI_FONT_GENERATOR}" "${CMAKE_CURRENT_LIST_DIR}/../scripts/compress_base_font.py"
        "${CMAKE_CURRENT_LIST_DIR}/../scripts/generate_ui_symbols.py"
        "${CMAKE_CURRENT_LIST_DIR}/../scripts/generate_language_assets.py" ${UI_FONT_INPUTS})
    set(UI_FONT_OPTIONS "")
    if(CONFIG_ESPTOOLPY_FLASHSIZE_4MB)
        set(UI_FONT_OPTIONS --solid-body)
    endif()
    execute_process(COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" "${UI_FONT_GENERATOR}"
        --root "${CMAKE_CURRENT_LIST_DIR}/.." --language "${XIAOKE_UI_LANGUAGE}"
        --out-dir "${UI_FONT_INCLUDE}" --heading-size "${NATIVE_HEADING}" --compact ${UI_FONT_OPTIONS}
        RESULT_VARIABLE UI_FONT_RESULT)
    if(NOT UI_FONT_RESULT EQUAL 0)
        message(FATAL_ERROR "Cannot generate complete font coverage for selected UI language")
    endif()
endif()

# Compress the built-in LAN page at build time without changing its sources.
set(LAN_WEB_ASSETS "")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/local_web")
    foreach(name index.html style.css install.js)
        set(source "${CMAKE_CURRENT_LIST_DIR}/network/local_web/${name}")
        set(output "${CMAKE_CURRENT_BINARY_DIR}/local_web/${name}.gz")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
        execute_process(
            COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" -c
                    "import gzip, pathlib, sys; src, dst = map(pathlib.Path, sys.argv[1:]); dst.write_bytes(gzip.compress(src.read_bytes(), mtime=0))"
                    "${source}" "${output}"
            RESULT_VARIABLE result)
        if(NOT result EQUAL 0)
            message(FATAL_ERROR "Could not compress ${source}")
        endif()
        list(APPEND LAN_WEB_ASSETS "${output}")
    endforeach()
endif()

# Retain complete UI asset licenses even when firmware is distributed alone.
# Configure also verifies the pinned ASCII font so its reviewed provenance cannot drift.
set(UI_LICENSE_SOURCE "")
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    set(UI_LICENSE_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/ui_license_notices.cpp")
    set(UI_LEGAL_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/../scripts/package_ui_licenses.py")
    set(UI_ASCII_SCRIPT "${CMAKE_CURRENT_LIST_DIR}/../scripts/generate_ascii_font.py")
    file(GLOB_RECURSE UI_LEGAL_INPUTS CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../licenses/*"
        "${CMAKE_CURRENT_LIST_DIR}/../components/*[Ll][Ii][Cc][Ee][Nn][Ss][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/../components/*[Nn][Oo][Tt][Ii][Cc][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/../components/*[Cc][Oo][Pp][Yy][Ii][Nn][Gg]*"
        "${CMAKE_CURRENT_LIST_DIR}/../optional_components/*[Ll][Ii][Cc][Ee][Nn][Ss][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/../optional_components/*[Nn][Oo][Tt][Ii][Cc][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/../optional_components/*[Cc][Oo][Pp][Yy][Ii][Nn][Gg]*"
        "${CMAKE_CURRENT_LIST_DIR}/ui/fonts/*"
        "${CMAKE_CURRENT_LIST_DIR}/network/wifi_portal/*[Ll][Ii][Cc][Ee][Nn][Ss][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/network/wifi_portal/*[Nn][Oo][Tt][Ii][Cc][Ee]*"
        "${CMAKE_CURRENT_LIST_DIR}/network/wifi_portal/*.json"
        "${CMAKE_CURRENT_LIST_DIR}/voice/*[Ll][Ii][Cc][Ee][Nn][Ss][Ee]*"
    )
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_LIST_DIR}/../LICENSE" "${CMAKE_CURRENT_LIST_DIR}/../NOTICE"
        "${CMAKE_CURRENT_LIST_DIR}/boards/common/base_display.cpp"
        "${UI_LEGAL_SCRIPT}" "${UI_ASCII_SCRIPT}" ${UI_LEGAL_INPUTS})
    execute_process(COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" "${UI_ASCII_SCRIPT}" --check
        RESULT_VARIABLE UI_ASCII_RESULT)
    if(NOT UI_ASCII_RESULT EQUAL 0)
        message(FATAL_ERROR "ASCII font no longer matches its reviewed licensed source")
    endif()
    execute_process(COMMAND "$ENV{IDF_PYTHON_ENV_PATH}/bin/python" "${UI_LEGAL_SCRIPT}"
        --root "${CMAKE_CURRENT_LIST_DIR}/.." --emit-cpp "${UI_LICENSE_SOURCE}"
        RESULT_VARIABLE UI_LEGAL_RESULT)
    if(NOT UI_LEGAL_RESULT EQUAL 0)
        message(FATAL_ERROR "Cannot generate complete firmware license notices")
    endif()
endif()

set(REGISTRATION_AUDIO "")
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND "XIAOKE_VOICE_AUDIO=1" IN_LIST BOARD_COMPILE_DEFINITIONS)
    set(REGISTRATION_AUDIO "${CMAKE_CURRENT_BINARY_DIR}/registration_digits.bin")
    configure_file("voice/registration/${XIAOKE_UI_LANGUAGE}.bin" "${REGISTRATION_AUDIO}" COPYONLY)
endif()

idf_component_register(
    SRCS
        "main.cpp"
        ${UI_LICENSE_SOURCE}
        "app_manager/AppManager.cpp"
        "app_manager/AppRegistry.cpp"
        "app_manager/LocalAppDisplay.cpp"
        "app_manager/CoreUpdate.cpp"
        "app_manager/NvsRecovery.cpp"
        "network/wifi_manager.cpp"
        "network/wifi_settings.cpp"
        "network/CredentialStorage.cpp"
        "network/network_handoff.cpp"
        "network/market_auth.cpp"
        "network/install_receipts.cpp"
        "network/dns_server.cpp"
        "network/http_client.cpp"
        "network/lan_install.cpp"
        "ui/manager_ui.cpp"
        "ui/qr/qrcodegen.c"
        ${LAB_UI_SRCS}
        "voice/client.cpp"
        "manifest/manifest_parser.cpp"
        ${UI_I18N_SOURCE}
        ${COMMON_BOARD_SRCS}
        ${BOARD_EXTRA_SRCS}
        "boards/common/base_display.cpp"
        ${BOARD_SRCS}
    INCLUDE_DIRS
        "${UI_I18N_INCLUDE}"
        "${UI_FONT_INCLUDE}"
        "."
        "app_manager"
        "network"
        "ui"
        "manifest"
        "config"
        "i18n"
        "boards/common"
        "boards/${BOARD_DIR}"
    EMBED_FILES
        "network/wifi_portal/wifi_configuration.html.gz"
        "network/wifi_portal/wifi_configuration_done.html.gz"
        ${LAN_WEB_ASSETS}
        ${REGISTRATION_AUDIO}
    REQUIRES
        nvs_flash
        esp_wifi
        esp_http_client
        tcp_transport
        http_parser
        app_update
        bootloader_support
        esp_partition
        spi_flash
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_spi
        esp_lcd
        esp_timer
        cjson
        mbedtls
        esp_netif
        esp_event
        esp_http_server
        esp-tls
        freertos
        lwip
        esp_hw_support
        ${BOARD_REQUIRES}
)

# --undefined extracts the object from libmain.a and prevents section GC/LTO
# from removing this intentionally unreferenced, extractable license metadata.
if(NOT CMAKE_BUILD_EARLY_EXPANSION)
    # Only the boot recovery unit needs the locked IDF's page reader and NVS lock.
    idf_component_get_property(nvs_dir nvs_flash COMPONENT_DIR)
    set_source_files_properties("app_manager/NvsRecovery.cpp" PROPERTIES
        INCLUDE_DIRECTORIES "${nvs_dir}/private_include;${nvs_dir}/src")
    # Leave the required update space in factory after adding the LAN installer.
    set_source_files_properties("network/lan_install.cpp" "network/http_client.cpp" "ui/manager_ui.cpp"
        PROPERTIES COMPILE_OPTIONS "-Oz")
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=xiaoke_ui_license_notices")
    target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--undefined=xiaoke_ota_image_identity")
endif()

# Propagate menuconfig OTA URL into C++ if present
if(CONFIG_OTA_BASE_URL)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE PLATFORM_BASE_URL=\"${CONFIG_OTA_BASE_URL}\")
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE
    XIAOKE_BOARD_NAME="${XIAOKE_BOARD_NAME}"
    XIAOKE_LAYOUT_ID="${XIAOKE_LAYOUT_ID}"
    XIAOKE_SINGLE_LANGUAGE=1
    XIAOKE_LANGUAGE_FONT_SELECTED=1
    ${BOARD_COMPILE_DEFINITIONS}
)
if(NOT CMAKE_BUILD_EARLY_EXPANSION AND
   (CONFIG_ESPTOOLPY_FLASHSIZE_4MB OR CONFIG_IDF_TARGET_ESP32P4 OR CONFIG_IDF_TARGET_ESP32S31))
    target_compile_options(${COMPONENT_LIB} PRIVATE -flto)
endif()

target_compile_definitions(${COMPONENT_LIB} PRIVATE I18N_DEFAULT_LANG=\"${XIAOKE_UI_LANGUAGE}\")

set(XIAOKE_UI_THEME "auto" CACHE STRING "Core display theme")
set_property(CACHE XIAOKE_UI_THEME PROPERTY STRINGS auto light dark mono)
if(NOT XIAOKE_UI_THEME MATCHES "^(auto|light|dark|mono)$")
    message(FATAL_ERROR "XIAOKE_UI_THEME must be auto, light, dark, or mono")
endif()
if((SCREEN_monochrome AND XIAOKE_UI_THEME STREQUAL "dark") OR
   (NOT SCREEN_monochrome AND XIAOKE_UI_THEME STREQUAL "mono"))
    message(FATAL_ERROR "XIAOKE_UI_THEME does not match the board display")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE XIAOKE_UI_DARK=$<STREQUAL:${XIAOKE_UI_THEME},dark>)
