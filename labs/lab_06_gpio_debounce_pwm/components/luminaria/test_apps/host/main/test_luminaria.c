#include <stdlib.h>

#include "botao_logica.h"
#include "curva_brilho.h"
#include "unity.h"

#define MS          1000LL
#define PASSO_US    (5 * MS)
#define DUTY_MAX    8192

static const botao_config_t CONFIG = { .debounce_us = 20 * MS, .longo_us = 800 * MS };

static botao_logica_t s_b;
static int64_t s_agora;
static int s_pressionado, s_solto, s_clique, s_longo;

void setUp(void)
{
    s_agora = 0;
    s_pressionado = s_solto = s_clique = s_longo = 0;
    botao_logica_iniciar(&s_b, &CONFIG, false, s_agora);
}

void tearDown(void)
{
}

static uint32_t amostrar(bool nivel, bool borda)
{
    const uint32_t e = botao_logica_amostrar(&s_b, nivel, borda, s_agora);
    s_pressionado += (e & BOTAO_PRESSIONADO) != 0;
    s_solto += (e & BOTAO_SOLTO) != 0;
    s_clique += (e & BOTAO_CLIQUE) != 0;
    s_longo += (e & BOTAO_LONGO) != 0;
    return e;
}

// Mantem o nivel por ms, amostrando a cada 5 ms; a primeira amostra traz a borda.
static void manter(bool nivel, int ms)
{
    const int64_t fim = s_agora + ms * MS;
    amostrar(nivel, true);
    while (s_agora + PASSO_US <= fim) {
        s_agora += PASSO_US;
        amostrar(nivel, false);
    }
    s_agora = fim;
}

static void repicar(int vezes)
{
    for (int i = 0; i < vezes; i++) {
        amostrar(i % 2 == 0, true);
        s_agora += 1 * MS;
    }
}

static void conferir(int pressionado, int solto, int clique, int longo)
{
    TEST_ASSERT_EQUAL_INT(pressionado, s_pressionado);
    TEST_ASSERT_EQUAL_INT(solto, s_solto);
    TEST_ASSERT_EQUAL_INT(clique, s_clique);
    TEST_ASSERT_EQUAL_INT(longo, s_longo);
}

static void test_toque_limpo_gera_um_clique(void)
{
    manter(true, 100);
    conferir(1, 0, 0, 0);
    manter(false, 100);
    conferir(1, 1, 1, 0);
}

static void test_repiques_ao_pressionar_e_ao_soltar(void)
{
    repicar(15);
    manter(true, 100);
    repicar(16);
    manter(false, 100);
    conferir(1, 1, 1, 0);
}

static void test_pulso_curto_e_ignorado(void)
{
    manter(true, 15);
    manter(false, 100);
    conferir(0, 0, 0, 0);
    TEST_ASSERT_FALSE(botao_logica_instavel(&s_b));
}

static void test_borda_entre_amostras_reinicia_a_contagem(void)
{
    amostrar(true, true);
    s_agora = 15 * MS;
    amostrar(true, true);  // o nivel voltou a ser o mesmo, mas houve repique
    s_agora = 30 * MS;
    TEST_ASSERT_EQUAL_UINT32(0, amostrar(true, false));
    s_agora = 35 * MS;
    TEST_ASSERT_EQUAL_UINT32(BOTAO_PRESSIONADO, amostrar(true, false));
}

static void test_toque_longo_sai_uma_vez_e_sem_clique(void)
{
    manter(true, 790);
    conferir(1, 0, 0, 0);
    TEST_ASSERT_EQUAL_INT64(800 * MS, botao_logica_prazo(&s_b));
    manter(true, 2000);
    conferir(1, 0, 0, 1);
    TEST_ASSERT_EQUAL_INT64(BOTAO_SEM_PRAZO, botao_logica_prazo(&s_b));
    manter(false, 100);
    conferir(1, 1, 0, 1);
}

static void test_soltar_logo_antes_do_prazo_e_clique(void)
{
    // O prazo vence durante o debounce da soltura.
    manter(true, 790);
    manter(false, 100);
    conferir(1, 1, 1, 0);
}

static void test_prazo_vencido_sem_amostra_ainda_e_longo(void)
{
    manter(true, 100);
    s_agora = 900 * MS;
    manter(false, 100);
    conferir(1, 1, 0, 1);
}

static void test_pressionado_ao_ligar_so_gera_solto(void)
{
    botao_logica_iniciar(&s_b, &CONFIG, true, 0);
    TEST_ASSERT_EQUAL_INT64(BOTAO_SEM_PRAZO, botao_logica_prazo(&s_b));
    manter(true, 2000);
    manter(false, 100);
    conferir(0, 1, 0, 0);
    manter(true, 100);
    manter(false, 100);
    conferir(1, 2, 1, 0);
}

static void test_curva_extremos_e_monotonia(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, curva_duty(0, DUTY_MAX));
    TEST_ASSERT_EQUAL_UINT32(DUTY_MAX, curva_duty(BRILHO_MAX, DUTY_MAX));
    TEST_ASSERT_EQUAL_UINT32(DUTY_MAX, curva_duty(BRILHO_MAX + 1, DUTY_MAX));
    TEST_ASSERT_UINT32_WITHIN(1, 1783, curva_duty(500, DUTY_MAX));  // 0,5^2,2 = 0,2176
    for (uint32_t b = 1; b <= BRILHO_MAX; b++) {
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(curva_duty(b - 1, DUTY_MAX), curva_duty(b, DUTY_MAX));
    }
}

static void test_transicao_termina_no_destino(void)
{
    TEST_ASSERT_EQUAL_UINT32(250, curva_transicao(250, 1000, 0, 400));
    TEST_ASSERT_EQUAL_UINT32(625, curva_transicao(250, 1000, 200, 400));
    TEST_ASSERT_EQUAL_UINT32(1000, curva_transicao(250, 1000, 400, 400));
    TEST_ASSERT_EQUAL_UINT32(0, curva_transicao(1000, 0, 500, 400));
    TEST_ASSERT_EQUAL_UINT32(500, curva_transicao(1000, 0, 200, 400));
}

static void test_respirar(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, curva_respirar(0, 3000));
    TEST_ASSERT_EQUAL_UINT32(BRILHO_MAX, curva_respirar(1500, 3000));
    TEST_ASSERT_EQUAL_UINT32(500, curva_respirar(2250, 3000));
    TEST_ASSERT_EQUAL_UINT32(0, curva_respirar(3000, 3000));
    TEST_ASSERT_EQUAL_UINT32(500, curva_respirar(curva_respirar_inicio(500, 3000), 3000));
}

static void test_fade_nunca_passa_da_duracao(void)
{
    for (uint32_t delta = 1; delta <= DUTY_MAX; delta++) {
        const curva_fade_t f = curva_fade(delta, 250);
        TEST_ASSERT_GREATER_THAN_UINT32(0, f.escala);
        TEST_ASSERT_GREATER_THAN_UINT32(0, f.ciclos);
        const uint32_t duracao = delta / f.escala * f.ciclos;
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(250, duracao);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT32(120, duracao);
    }
}

static void test_fade_respeita_os_limites_do_hardware(void)
{
    // Segmento final quase sem tempo, com o LED indo de aceso a apagado.
    curva_fade_t f = curva_fade(DUTY_MAX, 1);
    TEST_ASSERT_EQUAL_UINT32(CURVA_FADE_MAX, f.escala);
    TEST_ASSERT_EQUAL_UINT32(1, f.ciclos);
    f = curva_fade(1, 5000);
    TEST_ASSERT_EQUAL_UINT32(1, f.escala);
    TEST_ASSERT_EQUAL_UINT32(CURVA_FADE_MAX, f.ciclos);
}

void app_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_toque_limpo_gera_um_clique);
    RUN_TEST(test_repiques_ao_pressionar_e_ao_soltar);
    RUN_TEST(test_pulso_curto_e_ignorado);
    RUN_TEST(test_borda_entre_amostras_reinicia_a_contagem);
    RUN_TEST(test_toque_longo_sai_uma_vez_e_sem_clique);
    RUN_TEST(test_soltar_logo_antes_do_prazo_e_clique);
    RUN_TEST(test_prazo_vencido_sem_amostra_ainda_e_longo);
    RUN_TEST(test_pressionado_ao_ligar_so_gera_solto);
    RUN_TEST(test_curva_extremos_e_monotonia);
    RUN_TEST(test_transicao_termina_no_destino);
    RUN_TEST(test_respirar);
    RUN_TEST(test_fade_nunca_passa_da_duracao);
    RUN_TEST(test_fade_respeita_os_limites_do_hardware);
    exit(UNITY_END() == 0 ? 0 : 1);
}
