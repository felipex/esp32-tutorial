#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Eventos do botao; uma amostra pode gerar mais de um (mascara de bits). */
typedef enum {
    BOTAO_PRESSIONADO = 1 << 0,
    BOTAO_SOLTO = 1 << 1,
    BOTAO_CLIQUE = 1 << 2,  ///< solto antes do prazo do toque longo
    BOTAO_LONGO = 1 << 3,   ///< uma vez por toque, ainda pressionado
} botao_evento_t;

#define BOTAO_SEM_PRAZO INT64_MAX  ///< nada a fazer ate a proxima borda

typedef struct {
    int64_t debounce_us;  ///< tempo sem mudancas para aceitar um nivel
    int64_t longo_us;     ///< duracao do toque longo
} botao_config_t;

typedef struct {
    botao_config_t config;
    bool estavel;             ///< ultimo nivel aceito (true = pressionado)
    bool candidato;           ///< ultimo nivel lido
    bool consumido;           ///< este toque nao gera mais CLIQUE nem LONGO
    int64_t candidato_desde;  ///< ultima mudanca ou borda
    int64_t pressionado_em;
} botao_logica_t;

/**
 * @brief Inicia a logica com o nivel atual do pino.
 *
 * Um botao ja pressionado ao ligar nao gera CLIQUE nem LONGO, so SOLTO.
 */
void botao_logica_iniciar(botao_logica_t *b, const botao_config_t *config, bool pressionado,
                          int64_t agora_us);

/**
 * @brief Processa uma leitura do pino.
 *
 * @param houve_borda houve borda desde a amostra anterior, mesmo que o nivel
 *                    lido seja igual: um repique entre amostras tambem
 *                    reinicia a contagem de estabilidade.
 * @return mascara de botao_evento_t (0 = nenhum evento)
 */
uint32_t botao_logica_amostrar(botao_logica_t *b, bool pressionado, bool houve_borda,
                               int64_t agora_us);

/** @brief true enquanto o debounce esta em curso e o pino precisa ser amostrado. */
bool botao_logica_instavel(const botao_logica_t *b);

/** @brief Instante do toque longo pendente, ou BOTAO_SEM_PRAZO. */
int64_t botao_logica_prazo(const botao_logica_t *b);

#ifdef __cplusplus
}
#endif
