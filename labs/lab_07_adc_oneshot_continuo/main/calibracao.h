#pragma once

#include <stdint.h>

#include "esp_adc/adc_cali.h"
#include "esp_err.h"

/** @brief Cria a calibracao e registra no log qual dado do eFuse foi usado. */
esp_err_t calibracao_criar(adc_unit_t unidade, adc_cali_handle_t *ret_cali);

/** @brief Converte um valor bruto em mV; -1 em caso de erro. */
int calibracao_mv(adc_cali_handle_t cali, uint32_t bruto);
