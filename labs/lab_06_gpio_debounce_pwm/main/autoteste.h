#pragma once

#include "esp_err.h"

/** @brief Inicia os toques simulados; sem CONFIG_LAB06_AUTOTESTE, nao faz nada. */
esp_err_t autoteste_iniciar(void);
