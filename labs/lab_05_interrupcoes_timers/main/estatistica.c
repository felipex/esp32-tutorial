#include "estatistica.h"

#include "esp_attr.h"

void IRAM_ATTR estatistica_adicionar(estatistica_t *e, uint32_t valor)
{
    // _SAFE escolhe a variante de ISR ou de task conforme o contexto.
    portENTER_CRITICAL_SAFE(&e->mux);
    if (valor < e->minimo) {
        e->minimo = valor;
    }
    if (valor > e->maximo) {
        e->maximo = valor;
    }
    e->soma += valor;
    e->amostras++;
    portEXIT_CRITICAL_SAFE(&e->mux);
}

estatistica_resumo_t estatistica_ler_e_zerar(estatistica_t *e)
{
    // So a copia fica na secao critica; a divisao de 64 bits e feita fora dela.
    portENTER_CRITICAL(&e->mux);
    const uint32_t minimo = e->minimo;
    const uint32_t maximo = e->maximo;
    const uint32_t amostras = e->amostras;
    const uint64_t soma = e->soma;
    e->minimo = UINT32_MAX;
    e->maximo = 0;
    e->amostras = 0;
    e->soma = 0;
    portEXIT_CRITICAL(&e->mux);

    estatistica_resumo_t resumo = {0};
    if (amostras > 0) {
        resumo.minimo = minimo;
        resumo.media = (uint32_t)(soma / amostras);
        resumo.maximo = maximo;
        resumo.amostras = amostras;
    }
    return resumo;
}
