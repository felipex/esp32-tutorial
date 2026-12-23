#pragma once

#include "sdkconfig.h"

// Nucleos: rede no Core 0 (onde o IDF fixa o Wi-Fi por padrao), aplicacao no Core 1.
#define NET_CORE 0
#if CONFIG_FREERTOS_UNICORE
#define APP_CORE 0
#else
#define APP_CORE 1
#endif

// Prioridades (maior numero = maior prioridade)
#define SENSOR_PRIO    6
#define PROCESSA_PRIO  5
#define NET_TX_PRIO    5
#define LINK_SIM_PRIO  4
#define RELATORIO_PRIO 2

// Stacks em bytes (no ESP-IDF nao sao words)
#define SENSOR_STACK    3072
#define PROCESSA_STACK  4096
#define NET_TX_STACK    4096
#define LINK_SIM_STACK  3072
#define RELATORIO_STACK 4096

// Periodos: multiplos do tick de 10 ms
#define SENSOR_PERIOD_MS    50
#define RELATORIO_PERIOD_MS 5000
#define TOKEN_PERIOD_MS     250
#define LINK_UP_MS          20000
#define LINK_DOWN_MS        8000

// Buffers
#define SAMPLE_QUEUE_LEN  16
#define SAMPLES_PER_FRAME 10
#define FRAME_RING_BYTES  768
#define FRAME_MAX_LEN     112
#define TX_TOKENS_MAX     3

// Histerese do aviso de "cheio": so volta a avisar depois que o buffer esvaziar ate aqui.
// Sem ela, uma sobrecarga continua geraria um aviso a cada vaga aberta.
#define QUEUE_REARM_SPACES (SAMPLE_QUEUE_LEN / 2)
#define RING_REARM_BYTES   (FRAME_RING_BYTES / 3)

// Experimento: atraso por amostra em "processa". Acima de SENSOR_PERIOD_MS a fila enche.
#define PROCESSA_EXTRA_DELAY_MS 0
