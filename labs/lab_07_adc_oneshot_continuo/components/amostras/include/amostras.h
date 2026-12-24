#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Estatistica acumulada de leituras brutas do ADC, sem guardar as amostras. */
typedef struct {
    uint32_t n;
    uint32_t minimo;  ///< valido se n > 0
    uint32_t maximo;  ///< valido se n > 0
    uint64_t soma;
    uint64_t soma_quadrados;
} amostras_t;

void amostras_iniciar(amostras_t *a);
void amostras_adicionar(amostras_t *a, uint32_t valor);

/** @brief Media arredondada; 0 sem amostras. */
uint32_t amostras_media(const amostras_t *a);

/** @brief Desvio padrao (populacional), a medida da dispersao; 0 sem amostras. */
float amostras_desvio(const amostras_t *a);

#ifdef __cplusplus
}
#endif
