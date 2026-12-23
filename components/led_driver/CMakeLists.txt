# esp_driver_gpio e privado: led_driver.h nao inclui driver/gpio.h.
idf_component_register(
    SRCS "led_driver.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio
)
