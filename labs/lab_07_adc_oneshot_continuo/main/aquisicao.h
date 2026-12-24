#pragma once

#include "esp_err.h"

/** @brief Cria a task que alterna as fases oneshot e continua. */
esp_err_t aquisicao_iniciar(void);
