idf_component_register(SRCS "esp_lcd_ili9881c.c" INCLUDE_DIRS "include" REQUIRES esp_lcd PRIV_REQUIRES esp_driver_gpio)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ESP_LCD_ILI9881C_VER_MAJOR=1 ESP_LCD_ILI9881C_VER_MINOR=1 ESP_LCD_ILI9881C_VER_PATCH=0)
