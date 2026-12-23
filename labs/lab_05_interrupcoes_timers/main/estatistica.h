#pragma once

#include <stdint.h>

#include "freertos/FreeRTOS.h"

/** Acumulador de minimo/media/maximo, seguro entre ISRs, tasks e nucleos. */
typedef struct {
    portMUX_TYPE mux;
    uint32_t minimo;
    uint32_t maximo;
    uint32_t amostras;
    uint64_t soma;
} estatistica_t;

typedef struct {
    uint32_t minimo;
    uint32_t media;
    uint32_t maximo;
    uint32_t amostras;  ///< 0: os demais campos valem 0
} estatistica_resumo_t;

#define ESTATISTICA_INICIAL { .mux = portMUX_INITIALIZER_UNLOCKED, .minimo = UINT32_MAX }

/** @brief Acrescenta uma amostra. Pode ser chamada de ISR (fica em IRAM). */
void estatistica_adicionar(estatistica_t *e, uint32_t valor);

/** @brief Le o resumo e zera o acumulador. Chamar apenas de task. */
estatistica_resumo_t estatistica_ler_e_zerar(estatistica_t *e);
