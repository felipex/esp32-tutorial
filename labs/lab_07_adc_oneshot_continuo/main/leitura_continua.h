#pragma once

#include "esp_adc/adc_cali.h"
#include "esp_err.h"

/** @brief Fase 2: amostragem por DMA durante CONFIG_LAB07_DURACAO_S segundos. */
esp_err_t leitura_continua_executar(adc_unit_t unidade, adc_channel_t canal,
                                    adc_cali_handle_t cali);
