#pragma once

#include <stdint.h>

#include "esp_err.h"

/**
 * Sinal gerado pelo DAC. Niveis fixos e senoide usam o mesmo canal: encerre um
 * antes de iniciar o outro. Sem CONFIG_LAB07_SINAL_INTERNO, nada e gerado.
 */
esp_err_t sinal_nivel_iniciar(void);
esp_err_t sinal_nivel_definir(uint8_t valor);
void sinal_nivel_encerrar(void);

/** @brief Senoide centrada em metade da alimentacao, com metade da amplitude. */
esp_err_t sinal_seno_iniciar(void);
void sinal_seno_encerrar(void);
