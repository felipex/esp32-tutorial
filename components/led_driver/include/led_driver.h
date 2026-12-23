#pragma once

#include <stdbool.h>

#include "esp_err.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Handle opaco de um LED; criado por led_driver_new(). */
typedef struct led_driver *led_driver_handle_t;

/**
 * @brief Configuracao de um LED.
 *
 * O GPIO e um int (e nao gpio_num_t) para que este header nao exponha
 * driver/gpio.h: assim esp_driver_gpio fica como dependencia privada.
 */
typedef struct {
    int gpio_num;      ///< GPIO de saida ligado ao LED
    bool active_high;  ///< true: acende com nivel alto; false: com nivel baixo
} led_driver_config_t;

#ifdef CONFIG_LED_DRIVER_ACTIVE_HIGH
#define LED_DRIVER_DEFAULT_ACTIVE_HIGH true
#else
#define LED_DRIVER_DEFAULT_ACTIVE_HIGH false
#endif

/** Configuracao padrao vinda do Kconfig (menu "LED Driver"). */
#define LED_DRIVER_DEFAULT_CONFIG() {              \
    .gpio_num = CONFIG_LED_DRIVER_GPIO,            \
    .active_high = LED_DRIVER_DEFAULT_ACTIVE_HIGH, \
}

/**
 * @brief Cria um LED: configura o GPIO como saida e deixa o LED apagado.
 *
 * Aloca a instancia no heap (apenas aqui). Cada handle deve ser usado por
 * uma unica task: a API nao e thread-safe.
 *
 * @return ESP_OK, ESP_ERR_INVALID_ARG (GPIO nao serve como saida),
 *         ESP_ERR_NO_MEM ou erro do driver de GPIO.
 */
esp_err_t led_driver_new(const led_driver_config_t *config, led_driver_handle_t *ret_led);

/** @brief Apaga o LED, devolve o GPIO ao estado de reset e libera o handle. */
esp_err_t led_driver_delete(led_driver_handle_t led);

/** @brief Define o estado logico do LED (true = aceso). */
esp_err_t led_driver_set(led_driver_handle_t led, bool on);

esp_err_t led_driver_on(led_driver_handle_t led);
esp_err_t led_driver_off(led_driver_handle_t led);
esp_err_t led_driver_toggle(led_driver_handle_t led);

/** @brief Retorna o ultimo estado logico aplicado ao LED. */
esp_err_t led_driver_get_state(led_driver_handle_t led, bool *ret_on);

#ifdef __cplusplus
}
#endif
