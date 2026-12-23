idf_component_register(
    SRCS "app_main.c" "cargas.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES sys_monitor esp_timer
)
