#pragma once

#include "sdkconfig.h"
#include "soc/soc_caps.h"

#define INICIO_GPIO             CONFIG_CRONO_INICIO_GPIO
#define FIM_GPIO                CONFIG_CRONO_FIM_GPIO

// Nucleo das ISRs e da task do cronometro
#if CONFIG_FREERTOS_UNICORE
#define CRONO_NUCLEO            0
#else
#define CRONO_NUCLEO            1
#endif

#define CRONO_PRIORIDADE        10
#define CRONO_STACK             4096
#define CRONO_FILA_TAMANHO      32

#define AUTOTESTE_RESOLUCAO_HZ  1000000  // 1 tick = 1 us
#define AUTOTESTE_CICLO_US      500000   // um par de bordas a cada 500 ms

_Static_assert(INICIO_GPIO < FIM_GPIO, "o GPIO de inicio precisa ser menor que o de fim");
#if CONFIG_CRONO_AUTOTESTE
_Static_assert(FIM_GPIO <= SOC_GPIO_OUT_RANGE_MAX, "autoteste exige GPIOs com saida");
#endif
