set(panel_sources "esp_lcd_st7796.c" "esp_lcd_st7796_general.c")
if(IDF_TARGET STREQUAL "esp32p4")
    list(APPEND panel_sources "esp_lcd_st7796_mipi.c")
endif()
idf_component_register(SRCS ${panel_sources}
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "priv_include"
    REQUIRES esp_lcd
    PRIV_REQUIRES esp_driver_gpio esp_timer)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    ESP_LCD_ST7796_VER_MAJOR=1 ESP_LCD_ST7796_VER_MINOR=4 ESP_LCD_ST7796_VER_PATCH=0)
