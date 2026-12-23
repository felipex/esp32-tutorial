#include "estatistica.h"

#include <math.h>

void estatistica_iniciar(estatistica_t *e)
{
    *e = (estatistica_t){0};
}

void estatistica_adicionar(estatistica_t *e, int64_t valor)
{
    if (e->n == 0 || valor < e->minimo) {
        e->minimo = valor;
    }
    if (e->n == 0 || valor > e->maximo) {
        e->maximo = valor;
    }
    e->n++;
    // O segundo fator usa a media ja atualizada: e o que torna o metodo
    // numericamente estavel.
    const double delta = (double)valor - e->media;
    e->media += delta / e->n;
    e->m2 += delta * ((double)valor - e->media);
}

bool estatistica_desvio(const estatistica_t *e, double *ret_desvio)
{
    if (e->n < 2) {
        return false;
    }
    *ret_desvio = sqrt(e->m2 / (e->n - 1));
    return true;
}
