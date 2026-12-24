#include "curva_brilho.h"

#include <math.h>

#define GAMA 2.2f

uint32_t curva_duty(uint32_t brilho, uint32_t duty_max)
{
    if (brilho >= BRILHO_MAX) {
        return duty_max;
    }
    return (uint32_t)lroundf(powf((float)brilho / BRILHO_MAX, GAMA) * (float)duty_max);
}

uint32_t curva_transicao(uint32_t de, uint32_t para, int64_t decorrido_us, int64_t duracao_us)
{
    if (decorrido_us >= duracao_us) {
        return para;
    }
    if (decorrido_us <= 0) {
        return de;
    }
    return (uint32_t)((int64_t)de + ((int64_t)para - (int64_t)de) * decorrido_us / duracao_us);
}

uint32_t curva_respirar(int64_t t_us, int64_t ciclo_us)
{
    const int64_t metade = ciclo_us / 2;
    const int64_t fase = t_us % ciclo_us;
    return fase < metade ? curva_transicao(0, BRILHO_MAX, fase, metade)
                         : curva_transicao(BRILHO_MAX, 0, fase - metade, metade);
}

int64_t curva_respirar_inicio(uint32_t brilho, int64_t ciclo_us)
{
    return (int64_t)brilho * (ciclo_us / 2) / BRILHO_MAX;
}

curva_fade_t curva_fade(uint32_t delta, uint32_t ciclos_total)
{
    curva_fade_t f = { .escala = 1, .ciclos = 1 };
    if (delta > ciclos_total) {
        f.escala = (delta + ciclos_total - 1) / ciclos_total;
        if (f.escala > CURVA_FADE_MAX) {
            f.escala = CURVA_FADE_MAX;
        }
    } else {
        f.ciclos = ciclos_total / delta;
        if (f.ciclos > CURVA_FADE_MAX) {
            f.ciclos = CURVA_FADE_MAX;
        }
    }
    return f;
}
