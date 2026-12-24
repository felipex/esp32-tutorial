#include "amostras.h"

#include <math.h>

void amostras_iniciar(amostras_t *a)
{
    *a = (amostras_t) { .minimo = UINT32_MAX };
}

void amostras_adicionar(amostras_t *a, uint32_t valor)
{
    a->n++;
    a->soma += valor;
    a->soma_quadrados += (uint64_t)valor * valor;
    if (valor < a->minimo) {
        a->minimo = valor;
    }
    if (valor > a->maximo) {
        a->maximo = valor;
    }
}

uint32_t amostras_media(const amostras_t *a)
{
    return a->n == 0 ? 0 : (uint32_t)((a->soma + a->n / 2) / a->n);
}

float amostras_desvio(const amostras_t *a)
{
    if (a->n == 0) {
        return 0.0f;
    }
    // double: a diferenca entre dois numeros grandes perderia precisao em float.
    const double media = (double)a->soma / a->n;
    const double variancia = (double)a->soma_quadrados / a->n - media * media;
    return variancia > 0.0 ? (float)sqrt(variancia) : 0.0f;
}
