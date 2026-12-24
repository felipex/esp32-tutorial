#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BRILHO_MAX 1000  ///< brilho percebido, em milesimos
#define CURVA_FADE_MAX 1023  ///< limite de escala e de ciclos: campos de 10 bits do LEDC

/** Parametros de um fade do LEDC. */
typedef struct {
    uint32_t escala;  ///< variacao do duty por passo
    uint32_t ciclos;  ///< periodos de PWM por passo
} curva_fade_t;

/**
 * @brief Converte brilho percebido em duty: duty = duty_max * brilho^2,2.
 *
 * Usa ponto flutuante: nao chamar de ISR.
 */
uint32_t curva_duty(uint32_t brilho, uint32_t duty_max);

/** @brief Ponto da reta entre dois brilhos apos decorrido_us de duracao_us. */
uint32_t curva_transicao(uint32_t de, uint32_t para, int64_t decorrido_us, int64_t duracao_us);

/** @brief Brilho do efeito "respirar" (0 -> maximo -> 0) no instante t_us do ciclo. */
uint32_t curva_respirar(int64_t t_us, int64_t ciclo_us);

/** @brief Instante da subida do ciclo em que o brilho e o informado. */
int64_t curva_respirar_inicio(uint32_t brilho, int64_t ciclo_us);

/**
 * @brief Escolhe escala e ciclos para variar o duty em delta sem passar de
 *        ciclos_total periodos de PWM.
 *
 * ledc_set_fade_with_time() arredonda a escala para baixo e pode levar quase o
 * dobro do tempo pedido; aqui o erro e para menos. A excecao e uma variacao
 * grande em poucos periodos: a escala para em CURVA_FADE_MAX.
 *
 * @param delta        variacao do duty, maior que 0
 * @param ciclos_total duracao desejada, em periodos de PWM, maior que 0
 */
curva_fade_t curva_fade(uint32_t delta, uint32_t ciclos_total);

#ifdef __cplusplus
}
#endif
