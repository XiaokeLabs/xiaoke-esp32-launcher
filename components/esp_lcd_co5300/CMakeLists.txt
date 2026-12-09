idf_component_register(SRCS "esp_lcd_co5300.c" "esp_lcd_co5300_spi.c" "esp_lcd_co5300_mipi.c"
    INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "priv_include"
    REQUIRES esp_lcd PRIV_REQUIRES esp_driver_gpio esp_timer)
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    ESP_LCD_CO5300_VER_MAJOR=2 ESP_LCD_CO5300_VER_MINOR=2 ESP_LCD_CO5300_VER_PATCH=0)
