idf_component_register(
    SRCS "heartbeat.c"
    INCLUDE_DIRS "include"
    REQUIRES led_driver
    PRIV_REQUIRES freertos
)
