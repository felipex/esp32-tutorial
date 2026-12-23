#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "heartbeat_pattern.h"
// Dependencia publica: a API recebe um led_driver_handle_t, por isso o
// CMakeLists usa REQUIRES led_driver (e nao PRIV_REQUIRES).
#include "led_driver.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Handle opaco de um heartbeat; criado por heartbeat_new(). */
typedef struct heartbeat *heartbeat_handle_t;

/**
 * @brief Cria um heartbeat que controla um LED ja criado.
 *
 * O LED continua pertencendo a quem o criou: heartbeat_delete() nao o
 * libera. Cada handle deve ser usado por uma unica task.
 *
 * @return ESP_OK, ESP_ERR_INVALID_ARG (config invalida) ou ESP_ERR_NO_MEM.
 */
esp_err_t heartbeat_new(const heartbeat_config_t *config, led_driver_handle_t led,
                        heartbeat_handle_t *ret_hb);

/** @brief Apaga o LED e libera o heartbeat (o LED nao e liberado). */
esp_err_t heartbeat_delete(heartbeat_handle_t hb);

/**
 * @brief Atualiza o LED conforme o padrao (nao bloqueante, sem alocacao).
 *
 * @param ret_wait_ms  ms ate a proxima troca do LED: o chamador pode dormir
 *                     esse tempo em vez de chamar a funcao em polling.
 */
esp_err_t heartbeat_process(heartbeat_handle_t hb, uint32_t *ret_wait_ms);

#ifdef __cplusplus
}
#endif
