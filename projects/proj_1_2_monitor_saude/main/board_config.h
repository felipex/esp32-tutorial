#pragma once

#include "sdkconfig.h"

// O projeto nao usa GPIOs alem da UART0 (GPIO1/GPIO3), que leva os logs.

#define REDE_CORE 0
#if CONFIG_FREERTOS_UNICORE
#define APP_CORE 0
#else
#define APP_CORE 1
#endif

// Prioridades: todas acima da do monitor (1)
#define CARGA_CPU_PRIO   3
#define CARGA_STACK_PRIO 2
#define CARGA_HEAP_PRIO  2
#define EFEMERA_PRIO     2

// Stacks em bytes
#define CARGA_CPU_STACK   2048
#define CARGA_STACK_STACK 4096
#define CARGA_HEAP_STACK  3072
#define EFEMERA_STACK     2048

// carga_cpu: 30 ms ocupados a cada 100 ms = 30 % de um nucleo
#define CARGA_CPU_OCUPADO_MS 30
#define CARGA_CPU_PERIODO_MS 100

// carga_stack: aprofunda um degrau por vez ate restar a folga final, que fica
// abaixo do limite padrao de aviso do monitor (512).
#define CARGA_STACK_DEGRAU_BYTES 512
#define CARGA_STACK_FOLGA_FINAL  384
#define CARGA_STACK_INTERVALO_MS 10000

// carga_heap: retem um bloco por passo e libera todos no fim do ciclo
#define CARGA_HEAP_BLOCO_BYTES 4096
#define CARGA_HEAP_BLOCOS      12
#define CARGA_HEAP_PASSO_MS    1000

// Maior que o periodo do monitor (5 s), para existir em ao menos uma coleta
#define EFEMERA_VIDA_MS 7000
