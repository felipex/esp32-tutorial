#pragma once

#include "esp_err.h"

/** @brief Cria as tasks de carga, cada uma com um efeito conhecido no relatorio. */
esp_err_t cargas_start(void);
