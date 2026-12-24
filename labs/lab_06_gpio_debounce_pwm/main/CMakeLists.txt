idf_component_register(
    SRCS "app_main.c" "autoteste.c" "botao.c" "luz.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_ledc esp_timer luminaria
)
