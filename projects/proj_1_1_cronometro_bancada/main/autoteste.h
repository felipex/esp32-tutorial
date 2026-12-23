#pragma once

#include "esp_err.h"

/**
 * @brief Inicia o gerador de bordas nos pinos de inicio e fim.
 *
 * Os pinos ja devem estar em dreno aberto. A ISR fica no nucleo de quem chama.
 */
esp_err_t autoteste_iniciar(void);
