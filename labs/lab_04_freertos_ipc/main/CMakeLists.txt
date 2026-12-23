idf_component_register(
    SRCS "app_main.c" "pipeline.c" "tasks_app.c" "tasks_net.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_ringbuf esp_timer
)
