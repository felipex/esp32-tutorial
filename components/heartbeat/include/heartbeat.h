#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Inicializa o driver do LED e o gerador de heartbeat.
 *
 * Parametros vem do Kconfig (HEARTBEAT_PERIOD_MS, HEARTBEAT_PULSE_MS,
 * HEARTBEAT_PULSES).
 */
esp_err_t heartbeat_init(void);

/**
 * @brief Avanca a maquina de estados do heartbeat (nao bloqueante).
 *
 * Deve ser chamada periodicamente pela task da aplicacao. Controla o LED
 * conforme o padrao configurado sem alocar memoria nem dormir.
 */
void heartbeat_process(void);

#ifdef __cplusplus
}
#endif
