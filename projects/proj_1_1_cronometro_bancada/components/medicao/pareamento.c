#include "pareamento.h"

void pareamento_iniciar(pareamento_t *p, const pareamento_config_t *config)
{
    *p = (pareamento_t){ .config = *config };
}

bool pareamento_verificar_limite(pareamento_t *p, int64_t agora_us)
{
    if (!p->medindo || agora_us - p->inicio_us <= p->config.limite_us) {
        return false;
    }
    p->medindo = false;
    p->expiradas++;
    return true;
}

int64_t pareamento_restante_us(const pareamento_t *p, int64_t agora_us)
{
    if (!p->medindo) {
        return -1;
    }
    const int64_t restante = p->inicio_us + p->config.limite_us - agora_us;
    return restante > 0 ? restante : 0;
}

bool pareamento_descartar(pareamento_t *p)
{
    if (!p->medindo) {
        return false;
    }
    p->medindo = false;
    p->descartadas++;
    return true;
}

static pareamento_resultado_t processar_inicio(pareamento_t *p, int64_t instante_us)
{
    if (p->medindo) {
        p->repiques++;
        return PAREAMENTO_IGNORADA;
    }
    if (p->em_rearme && instante_us - p->fim_us < p->config.rearme_us) {
        p->repiques++;
        return PAREAMENTO_IGNORADA;
    }
    p->em_rearme = false;
    p->medindo = true;
    p->inicio_us = instante_us;
    return PAREAMENTO_INICIADA;
}

static pareamento_resultado_t processar_fim(pareamento_t *p, int64_t instante_us,
                                            int64_t *ret_duracao_us)
{
    if (!p->medindo) {
        p->fins_sem_inicio++;
        return PAREAMENTO_IGNORADA;
    }
    p->medindo = false;
    p->em_rearme = true;
    p->fim_us = instante_us;
    *ret_duracao_us = instante_us - p->inicio_us;
    return PAREAMENTO_CONCLUIDA;
}

pareamento_resultado_t pareamento_borda(pareamento_t *p, borda_t borda, int64_t instante_us,
                                        int64_t *ret_duracao_us)
{
    const bool expirou = pareamento_verificar_limite(p, instante_us);
    const pareamento_resultado_t resultado = borda == BORDA_INICIO
                                                 ? processar_inicio(p, instante_us)
                                                 : processar_fim(p, instante_us, ret_duracao_us);
    return expirou ? PAREAMENTO_EXPIRADA : resultado;
}
