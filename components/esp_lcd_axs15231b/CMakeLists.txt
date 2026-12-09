idf_component_register(SRCS "esp_lcd_axs15231b.c" "esp_lcd_axs15231b_mipi.c" INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "priv_include" REQUIRES esp_lcd esp_lcd_touch PRIV_REQUIRES esp_driver_gpio)
target_compile_definitions(${COMPONENT_LIB} PRIVATE ESP_LCD_AXS15231B_VER_MAJOR=2 ESP_LCD_AXS15231B_VER_MINOR=1 ESP_LCD_AXS15231B_VER_PATCH=1)
