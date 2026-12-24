#pragma once

#include "hal/adc_types.h"
#include "hal/dac_types.h"
#include "sdkconfig.h"

// Entrada: 12 dB cobre a maior faixa, com boa exatidao ate cerca de 2,5 V
#define ADC_ENTRADA_GPIO        CONFIG_LAB07_ADC_GPIO
#define ADC_ENTRADA_ATENUACAO   ADC_ATTEN_DB_12
#define ADC_ENTRADA_BITS        ADC_BITWIDTH_12

// Sinal de teste: DAC canal 0 = GPIO25 no ESP32
#define DAC_CANAL               DAC_CHAN_0
#define DAC_GPIO                25
#define DAC_VREF_MV             3300  // nominal: o DAC usa a alimentacao da placa

#if CONFIG_FREERTOS_UNICORE
#define APP_NUCLEO              0
#else
#define APP_NUCLEO              1
#endif
#define AQUISICAO_PRIORIDADE    10
#define AQUISICAO_STACK         4096
#define PAUSA_MS                2000

#define ONESHOT_LEITURAS        64
#define ONESHOT_ACOMODACAO_MS   10

// Cada resultado ocupa 2 bytes no ESP32: 1024 bytes = 512 amostras
#define CONTINUO_BLOCO_BYTES    1024
#define CONTINUO_BLOCOS_NO_POOL 8
#define CONTINUO_ESPERA_MS      500
#define CONTINUO_RELATORIO_US   (1000 * 1000)
#define CONSUMIDOR_ATRASO_MS    30
