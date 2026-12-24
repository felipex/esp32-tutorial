#pragma once

#include "sdkconfig.h"

// Pinos e tempos ajustaveis no menuconfig, menu "Lab 06"
#define AUTOTESTE_GPIO          18
#if CONFIG_LAB06_AUTOTESTE
#define BOTAO_GPIO              AUTOTESTE_GPIO
#else
#define BOTAO_GPIO              CONFIG_LAB06_BOTAO_GPIO
#endif
#define LED_GPIO                CONFIG_LAB06_LED_GPIO

// Nucleo das ISRs e das tasks da aplicacao
#if CONFIG_FREERTOS_UNICORE
#define APP_NUCLEO              0
#else
#define APP_NUCLEO              1
#endif

#define BOTAO_PRIORIDADE        10
#define BOTAO_STACK             3072
#define BOTAO_AMOSTRA_MS        5

#define LUZ_PRIORIDADE          5
#define LUZ_STACK               3072
#define LUZ_FILA_TAMANHO        8

// No Core 0, para que a espera ativa dos repiques nao atrase o botao
#define AUTOTESTE_NUCLEO        0
#define AUTOTESTE_PRIORIDADE    2
#define AUTOTESTE_STACK         3072

// 80 MHz / 5 kHz = 16000 contagens por periodo: cabem 13 bits (8192), nao 14
#define PWM_FREQ_HZ             5000
#define PWM_BITS                LEDC_TIMER_13_BIT
#define PWM_DUTY_MAX            (1U << 13)
#define PWM_TIMER               LEDC_TIMER_0
#define PWM_CANAL               LEDC_CHANNEL_0

#define SEGMENTO_MS             50
#define SEGMENTO_LIMITE_MS      (SEGMENTO_MS * 4)

_Static_assert(BOTAO_GPIO != LED_GPIO, "botao e LED usam o mesmo GPIO");
_Static_assert(CONFIG_LAB06_LONGO_MS > CONFIG_LAB06_DEBOUNCE_MS,
               "toque longo deve durar mais que o debounce");
_Static_assert(CONFIG_FREERTOS_HZ * BOTAO_AMOSTRA_MS >= 1000,
               "o tick do FreeRTOS e longo demais para a amostragem do botao");
