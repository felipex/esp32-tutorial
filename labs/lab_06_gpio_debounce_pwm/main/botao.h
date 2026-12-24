#pragma once

#include <stdint.h>

#include "botao_logica.h"
#include "esp_err.h"

/** Chamado na task "botao" com uma mascara de botao_evento_t. Nao pode bloquear. */
typedef void (*botao_callback_t)(uint32_t eventos);

typedef struct {
    uint32_t bordas;  ///< interrupcoes recebidas, incluindo repiques
    uint32_t pressionados;
    uint32_t soltos;
    uint32_t cliques;
    uint32_t longos;
} botao_contadores_t;

/** @brief Cria a task do botao, que configura o GPIO e a ISR no proprio nucleo. */
esp_err_t botao_iniciar(botao_callback_t ao_evento);

/** @brief Le os contadores acumulados; pode ser chamada de qualquer task. */
botao_contadores_t botao_contadores(void);
