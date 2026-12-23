#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Estatistica incremental (algoritmo de Welford): nao guarda as amostras. */
typedef struct {
    uint32_t n;
    double media;
    double m2;  ///< soma dos quadrados dos desvios em relacao a media
    int64_t minimo;
    int64_t maximo;
} estatistica_t;

/** @brief Zera o acumulador. */
void estatistica_iniciar(estatistica_t *e);

void estatistica_adicionar(estatistica_t *e, int64_t valor);

/**
 * @brief Desvio padrao amostral (divisor n - 1).
 *
 * @return false se houver menos de 2 amostras (desvio indefinido).
 */
bool estatistica_desvio(const estatistica_t *e, double *ret_desvio);

#ifdef __cplusplus
}
#endif
