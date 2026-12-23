#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "sdkconfig.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parametros de um padrao de heartbeat.
 *
 * Cada ciclo de period_ms comeca com `pulses` pulsos: pulse_ms aceso e
 * pulse_ms apagado. O resto do ciclo fica apagado.
 */
typedef struct {
    uint32_t period_ms;
    uint32_t pulse_ms;
    uint32_t pulses;
} heartbeat_config_t;

/** Configuracao padrao vinda do Kconfig (menu "Heartbeat"). */
#define HEARTBEAT_DEFAULT_CONFIG() {          \
    .period_ms = CONFIG_HEARTBEAT_PERIOD_MS,  \
    .pulse_ms = CONFIG_HEARTBEAT_PULSE_MS,    \
    .pulses = CONFIG_HEARTBEAT_PULSES,        \
}

/**
 * @brief Verifica se os pulsos (e suas pausas) cabem no periodo.
 *
 * @return ESP_OK ou ESP_ERR_INVALID_ARG.
 */
esp_err_t heartbeat_config_validate(const heartbeat_config_t *config);

/**
 * @brief Calcula o estado do LED num instante do padrao (funcao pura).
 *
 * Nao depende de hardware nem de FreeRTOS, por isso e testada no host.
 *
 * @param config          configuracao ja validada
 * @param elapsed_ms      tempo desde o inicio de um ciclo (qualquer valor; usa modulo do periodo)
 * @param ret_ms_to_next  opcional: ms ate a proxima troca de estado (sempre >= 1)
 * @return true se o LED deve estar aceso.
 */
bool heartbeat_pattern_eval(const heartbeat_config_t *config, uint32_t elapsed_ms,
                            uint32_t *ret_ms_to_next);

#ifdef __cplusplus
}
#endif
