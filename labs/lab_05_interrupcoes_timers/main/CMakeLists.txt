idf_component_register(
    SRCS "app_main.c" "estatistica.c" "eventos.c" "timers.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_driver_gpio esp_driver_gptimer esp_timer led_driver
)
