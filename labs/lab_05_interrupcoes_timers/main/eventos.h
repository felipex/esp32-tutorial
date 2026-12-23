#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "estatistica.h"

/** Latencias do autoteste, em ciclos de CPU. */
extern estatistica_t g_latencia_isr;   ///< borda -> entrada no handler da ISR
extern estatistica_t g_latencia_task;  ///< handler da ISR -> task "eventos"

/**
 * @brief Cria a fila, o timer do LED e as tasks "eventos" e "gerador".
 *
 * As interrupcoes sao instaladas pela propria task "eventos", para que rodem
 * em APP_NUCLEO.
 */
esp_err_t eventos_iniciar(void);

/** @brief Eventos descartados pelas ISRs por fila cheia, desde o boot. */
uint32_t eventos_perdidos(void);
