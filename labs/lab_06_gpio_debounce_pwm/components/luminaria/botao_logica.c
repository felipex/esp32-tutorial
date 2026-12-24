#include "botao_logica.h"

void botao_logica_iniciar(botao_logica_t *b, const botao_config_t *config, bool pressionado,
                          int64_t agora_us)
{
    *b = (botao_logica_t) {
        .config = *config,
        .estavel = pressionado,
        .candidato = pressionado,
        .consumido = pressionado,
        .candidato_desde = agora_us,
        .pressionado_em = agora_us,
    };
}

uint32_t botao_logica_amostrar(botao_logica_t *b, bool pressionado, bool houve_borda,
                               int64_t agora_us)
{
    uint32_t eventos = 0;

    if (pressionado != b->candidato || houve_borda) {
        b->candidato = pressionado;
        b->candidato_desde = agora_us;
    }

    if (b->candidato != b->estavel &&
        agora_us - b->candidato_desde >= b->config.debounce_us) {
        b->estavel = b->candidato;
        if (b->estavel) {
            b->pressionado_em = b->candidato_desde;
            b->consumido = false;
            eventos |= BOTAO_PRESSIONADO;
        } else {
            eventos |= BOTAO_SOLTO;
            if (!b->consumido) {
                // O prazo pode ter vencido sem amostra, se a task atrasou.
                const int64_t duracao = b->candidato_desde - b->pressionado_em;
                eventos |= duracao >= b->config.longo_us ? BOTAO_LONGO : BOTAO_CLIQUE;
                b->consumido = true;
            }
        }
    }

    // Exige o nivel atual pressionado: quem ja esta soltando nao vira toque longo.
    if (agora_us >= botao_logica_prazo(b)) {
        b->consumido = true;
        eventos |= BOTAO_LONGO;
    }
    return eventos;
}

bool botao_logica_instavel(const botao_logica_t *b)
{
    return b->candidato != b->estavel;
}

int64_t botao_logica_prazo(const botao_logica_t *b)
{
    if (!b->estavel || !b->candidato || b->consumido) {
        return BOTAO_SEM_PRAZO;
    }
    return b->pressionado_em + b->config.longo_us;
}
