#pragma once

#include "sdkconfig.h"

// Pinos (ajustaveis no menuconfig, menu "Lab 05"; o LED fica em "LED Driver")
#define BOTAO_GPIO              CONFIG_LAB05_BOTAO_GPIO
#define AUTOTESTE_GPIO          CONFIG_LAB05_AUTOTESTE_GPIO

// Nucleo das ISRs e das tasks da aplicacao
#if CONFIG_FREERTOS_UNICORE
#define APP_NUCLEO              0
#else
#define APP_NUCLEO              1
#endif

// eventos > gerador: a task de eventos assume a CPU logo na saida da ISR
#define EVENTOS_PRIORIDADE      10
#define EVENTOS_STACK           3072
#define GERADOR_PRIORIDADE      5
#define GERADOR_STACK           2048
#define FILA_TAMANHO            16

#define GPTIMER_RESOLUCAO_HZ    1000000  // 1 tick = 1 us
#define TIMER_PERIODO_US        1000     // mesmo periodo no GPTimer e no esp_timer
#define ALARMES_POR_AUTOTESTE   100      // uma borda de autoteste a cada 100 ms

#define LED_PULSO_US            (200 * 1000)
#define CARGA_PERIODO_US        (100 * 1000)
#define CARGA_DURACAO_US        3000
#define RELATORIO_MS            5000

_Static_assert(BOTAO_GPIO != AUTOTESTE_GPIO, "botao e autoteste usam o mesmo GPIO");
_Static_assert(BOTAO_GPIO != CONFIG_LED_DRIVER_GPIO, "botao e LED usam o mesmo GPIO");
_Static_assert(AUTOTESTE_GPIO != CONFIG_LED_DRIVER_GPIO, "autoteste e LED usam o mesmo GPIO");
