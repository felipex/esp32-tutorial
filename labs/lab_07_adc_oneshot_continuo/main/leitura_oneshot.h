#pragma once

#include "esp_adc/adc_cali.h"
#include "esp_err.h"

/** @brief Fase 1: compara leitura unica e media de varias leituras. */
esp_err_t leitura_oneshot_executar(adc_unit_t unidade, adc_channel_t canal, adc_cali_handle_t cali);
