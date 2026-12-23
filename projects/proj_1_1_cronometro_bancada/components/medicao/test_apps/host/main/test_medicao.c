#include <math.h>
#include <stdlib.h>

#include "estatistica.h"
#include "pareamento.h"
#include "unity.h"

static const pareamento_config_t CONFIG = { .rearme_us = 50000, .limite_us = 1000000 };

static pareamento_t s_p;
static int64_t s_duracao;

void setUp(void)
{
    pareamento_iniciar(&s_p, &CONFIG);
    s_duracao = -1;
}

void tearDown(void)
{
}

static pareamento_resultado_t borda(borda_t b, int64_t t)
{
    return pareamento_borda(&s_p, b, t, &s_duracao);
}

static void test_medida_normal(void)
{
    TEST_ASSERT_EQUAL(PAREAMENTO_INICIADA, borda(BORDA_INICIO, 10));
    TEST_ASSERT_EQUAL(PAREAMENTO_CONCLUIDA, borda(BORDA_FIM, 1510));
    TEST_ASSERT_EQUAL_INT64(1500, s_duracao);
    TEST_ASSERT_FALSE(s_p.medindo);
}

static void test_repique_de_inicio_mantem_a_primeira_borda(void)
{
    borda(BORDA_INICIO, 1000);
    TEST_ASSERT_EQUAL(PAREAMENTO_IGNORADA, borda(BORDA_INICIO, 1200));
    TEST_ASSERT_EQUAL(PAREAMENTO_CONCLUIDA, borda(BORDA_FIM, 3000));
    TEST_ASSERT_EQUAL_INT64(2000, s_duracao);
    TEST_ASSERT_EQUAL_UINT32(1, s_p.repiques);
}

static void test_fim_sem_inicio_e_repique_de_fim(void)
{
    TEST_ASSERT_EQUAL(PAREAMENTO_IGNORADA, borda(BORDA_FIM, 5));
    borda(BORDA_INICIO, 10);
    borda(BORDA_FIM, 20);
    TEST_ASSERT_EQUAL(PAREAMENTO_IGNORADA, borda(BORDA_FIM, 25));
    TEST_ASSERT_EQUAL_INT64(10, s_duracao);
    TEST_ASSERT_EQUAL_UINT32(2, s_p.fins_sem_inicio);
}

static void test_rearme(void)
{
    // O rearme nao vale antes da primeira medida, mesmo perto do instante 0.
    TEST_ASSERT_EQUAL(PAREAMENTO_INICIADA, borda(BORDA_INICIO, 0));
    borda(BORDA_FIM, 100);
    TEST_ASSERT_EQUAL(PAREAMENTO_IGNORADA, borda(BORDA_INICIO, 100 + 49999));
    TEST_ASSERT_EQUAL(PAREAMENTO_INICIADA, borda(BORDA_INICIO, 100 + 50000));
}

static void test_limite(void)
{
    TEST_ASSERT_EQUAL_INT64(-1, pareamento_restante_us(&s_p, 0));
    borda(BORDA_INICIO, 0);
    TEST_ASSERT_EQUAL_INT64(400000, pareamento_restante_us(&s_p, 600000));
    TEST_ASSERT_FALSE(pareamento_verificar_limite(&s_p, 1000000));
    TEST_ASSERT_TRUE(pareamento_verificar_limite(&s_p, 1000001));
    TEST_ASSERT_FALSE(pareamento_verificar_limite(&s_p, 1000002));
    TEST_ASSERT_EQUAL_UINT32(1, s_p.expiradas);
}

static void test_bordas_apos_o_limite(void)
{
    // Um fim atrasado nao vira medida.
    borda(BORDA_INICIO, 0);
    TEST_ASSERT_EQUAL(PAREAMENTO_EXPIRADA, borda(BORDA_FIM, 2000000));
    TEST_ASSERT_FALSE(s_p.medindo);
    TEST_ASSERT_EQUAL_INT64(-1, s_duracao);

    // Um inicio atrasado cancela a medida antiga e comeca outra.
    borda(BORDA_INICIO, 3000000);
    TEST_ASSERT_EQUAL(PAREAMENTO_EXPIRADA, borda(BORDA_INICIO, 5000000));
    TEST_ASSERT_TRUE(s_p.medindo);
    TEST_ASSERT_EQUAL(PAREAMENTO_CONCLUIDA, borda(BORDA_FIM, 5000300));
    TEST_ASSERT_EQUAL_INT64(300, s_duracao);
}

static void test_descarte(void)
{
    TEST_ASSERT_FALSE(pareamento_descartar(&s_p));
    borda(BORDA_INICIO, 0);
    TEST_ASSERT_TRUE(pareamento_descartar(&s_p));
    TEST_ASSERT_EQUAL(PAREAMENTO_IGNORADA, borda(BORDA_FIM, 10));
    TEST_ASSERT_EQUAL_UINT32(1, s_p.descartadas);
}

static void test_intervalo_maior_que_32_bits(void)
{
    const pareamento_config_t longo = { .rearme_us = 0, .limite_us = 6000000000LL };
    pareamento_iniciar(&s_p, &longo);
    borda(BORDA_INICIO, 1);
    TEST_ASSERT_EQUAL(PAREAMENTO_CONCLUIDA, borda(BORDA_FIM, 5000000001LL));
    TEST_ASSERT_TRUE(s_duracao == 5000000000LL);
}

static bool proximo(double a, double b)
{
    return fabs(a - b) < 1e-9;
}

static void test_estatistica_conhecida(void)
{
    // Media 5; soma dos quadrados dos desvios 32; desvio amostral sqrt(32/7).
    const int64_t valores[] = { 2, 4, 4, 4, 5, 5, 7, 9 };
    estatistica_t e;
    estatistica_iniciar(&e);
    for (size_t i = 0; i < sizeof(valores) / sizeof(valores[0]); i++) {
        estatistica_adicionar(&e, valores[i]);
    }
    double desvio = 0;
    TEST_ASSERT_TRUE(estatistica_desvio(&e, &desvio));
    TEST_ASSERT_TRUE(proximo(e.media, 5.0));
    TEST_ASSERT_TRUE(proximo(desvio, sqrt(32.0 / 7.0)));
    TEST_ASSERT_EQUAL_INT64(2, e.minimo);
    TEST_ASSERT_EQUAL_INT64(9, e.maximo);
}

static void test_estatistica_poucas_amostras_e_reinicio(void)
{
    estatistica_t e;
    double desvio = -1;
    estatistica_iniciar(&e);
    TEST_ASSERT_FALSE(estatistica_desvio(&e, &desvio));
    estatistica_adicionar(&e, 100);
    TEST_ASSERT_FALSE(estatistica_desvio(&e, &desvio));
    estatistica_adicionar(&e, 100);
    TEST_ASSERT_TRUE(estatistica_desvio(&e, &desvio));
    TEST_ASSERT_TRUE(proximo(desvio, 0.0));

    // Apos reiniciar, minimo e maximo antigos nao podem sobrar.
    estatistica_iniciar(&e);
    estatistica_adicionar(&e, 500);
    TEST_ASSERT_EQUAL_UINT32(1, e.n);
    TEST_ASSERT_EQUAL_INT64(500, e.minimo);
    TEST_ASSERT_EQUAL_INT64(500, e.maximo);
}

void app_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_medida_normal);
    RUN_TEST(test_repique_de_inicio_mantem_a_primeira_borda);
    RUN_TEST(test_fim_sem_inicio_e_repique_de_fim);
    RUN_TEST(test_rearme);
    RUN_TEST(test_limite);
    RUN_TEST(test_bordas_apos_o_limite);
    RUN_TEST(test_descarte);
    RUN_TEST(test_intervalo_maior_que_32_bits);
    RUN_TEST(test_estatistica_conhecida);
    RUN_TEST(test_estatistica_poucas_amostras_e_reinicio);
    exit(UNITY_END() == 0 ? 0 : 1);
}
