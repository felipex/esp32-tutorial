idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_hw_support spi_flash esp_partition esp_app_format esp_system
)
