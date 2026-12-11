idf_component_register(SRCS "main.c"
                    PRIV_REQUIRES esp_adc
                    INCLUDE_DIRS "."
                    REQUIRES esp_driver_gpio esp_driver_ledc esp_adc esp_timer freertos spi_flash
                    )
