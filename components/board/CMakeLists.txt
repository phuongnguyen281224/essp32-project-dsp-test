idf_component_register(SRCS "board_led.c" "board_lcd.c" INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_lcd esp_driver_spi esp_driver_gpio)
