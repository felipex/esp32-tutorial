#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configura o GPIO do LED e o deixa apagado.
 *
 * GPIO e polaridade vem do Kconfig (LED_DRIVER_GPIO e LED_DRIVER_ACTIVE_HIGH).
 */
esp_err_t led_driver_init(void);

/**
 * @brief Define o estado logico do LED (true = aceso).
 */
esp_err_t led_driver_set(bool on);

esp_err_t led_driver_on(void);
esp_err_t led_driver_off(void);
esp_err_t led_driver_toggle(void);

/**
 * @brief Retorna o ultimo estado logico aplicado ao LED.
 */
bool led_driver_get_state(void);

#ifdef __cplusplus
}
#endif
