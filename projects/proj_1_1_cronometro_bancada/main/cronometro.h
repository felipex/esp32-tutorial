#pragma once

#include "esp_err.h"

/**
 * @brief Cria a fila e a task do cronometro.
 *
 * As interrupcoes sao instaladas pela propria task, para rodarem em
 * CRONO_NUCLEO. Falhas nessa etapa reiniciam o chip (ESP_ERROR_CHECK).
 */
esp_err_t cronometro_iniciar(void);
