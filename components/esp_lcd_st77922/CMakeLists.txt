idf_component_register(SRCS "esp_lcd_st77922.c" "esp_lcd_st77922_general.c" "esp_lcd_st77922_rgb.c" "esp_lcd_st77922_mipi.c"
    INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "priv_include"
    REQUIRES esp_lcd PRIV_REQUIRES esp_driver_gpio esp_timer)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    ESP_LCD_ST77922_VER_MAJOR=2 ESP_LCD_ST77922_VER_MINOR=1 ESP_LCD_ST77922_VER_PATCH=1)
