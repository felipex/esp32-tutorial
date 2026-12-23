#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BORDA_INICIO,
    BORDA_FIM,
} borda_t;

typedef enum {
    PAREAMENTO_IGNORADA,   ///< borda sem efeito; ver os contadores
    PAREAMENTO_INICIADA,   ///< medida em andamento
    PAREAMENTO_CONCLUIDA,  ///< duracao disponivel
    PAREAMENTO_EXPIRADA,   ///< a medida anterior passou do limite; se a borda
                           ///< era de inicio, uma nova medida ja comecou
} pareamento_resultado_t;

typedef struct {
    int64_t rearme_us;  ///< tempo apos uma medida em que inicios sao ignorados
    int64_t limite_us;  ///< duracao maxima de uma medida
} pareamento_config_t;

/** Maquina de estados inicio -> fim. Usar por uma unica task. */
typedef struct {
    pareamento_config_t config;
    bool medindo;
    bool em_rearme;
    int64_t inicio_us;
    int64_t fim_us;
    uint32_t repiques;         ///< inicios durante uma medida ou no rearme
    uint32_t fins_sem_inicio;
    uint32_t expiradas;
    uint32_t descartadas;
} pareamento_t;

void pareamento_iniciar(pareamento_t *p, const pareamento_config_t *config);

/**
 * @brief Processa uma borda.
 *
 * @param ret_duracao_us  escrito somente quando o retorno e PAREAMENTO_CONCLUIDA
 */
pareamento_resultado_t pareamento_borda(pareamento_t *p, borda_t borda, int64_t instante_us,
                                        int64_t *ret_duracao_us);

/** @brief Cancela a medida em andamento se ela passou do limite. */
bool pareamento_verificar_limite(pareamento_t *p, int64_t agora_us);

/** @brief Tempo ate o limite da medida em andamento, ou -1 se parado. */
int64_t pareamento_restante_us(const pareamento_t *p, int64_t agora_us);

/** @brief Abandona a medida em andamento (ex.: bordas perdidas). */
bool pareamento_descartar(pareamento_t *p);

#ifdef __cplusplus
}
#endif
