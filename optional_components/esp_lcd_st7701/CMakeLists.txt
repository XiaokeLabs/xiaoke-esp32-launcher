idf_component_register(SRCS "esp_lcd_st7701.c" "esp_lcd_st7701_mipi.c" INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "priv_include" REQUIRES esp_lcd PRIV_REQUIRES esp_driver_gpio)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ESP_LCD_ST7701_VER_MAJOR=2 ESP_LCD_ST7701_VER_MINOR=0 ESP_LCD_ST7701_VER_PATCH=3)
