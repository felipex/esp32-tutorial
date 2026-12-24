#include <stdbool.h>
#include <stdlib.h>

#include "amostras.h"
#include "unity.h"

static amostras_t s_a;

void setUp(void)
{
    amostras_iniciar(&s_a);
}

void tearDown(void)
{
}

// O Unity do IDF vem com asserts de ponto flutuante opcionais.
static bool proximo(float valor, float esperado)
{
    const float d = valor - esperado;
    return d < 0.001f && d > -0.001f;
}

static void test_valores_conhecidos(void)
{
    const uint32_t v[] = { 2, 4, 4, 4, 5, 5, 7, 9 };
    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
        amostras_adicionar(&s_a, v[i]);
    }
    TEST_ASSERT_EQUAL_UINT32(8, s_a.n);
    TEST_ASSERT_EQUAL_UINT32(2, s_a.minimo);
    TEST_ASSERT_EQUAL_UINT32(9, s_a.maximo);
    TEST_ASSERT_EQUAL_UINT32(5, amostras_media(&s_a));
    TEST_ASSERT_TRUE(proximo(amostras_desvio(&s_a), 2.0f));
}

static void test_media_arredonda(void)
{
    amostras_adicionar(&s_a, 1);
    amostras_adicionar(&s_a, 2);
    TEST_ASSERT_EQUAL_UINT32(2, amostras_media(&s_a));
}

static void test_nenhuma_amostra(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, amostras_media(&s_a));
    TEST_ASSERT_TRUE(proximo(amostras_desvio(&s_a), 0.0f));
}

static void test_uma_amostra_zero(void)
{
    amostras_adicionar(&s_a, 0);
    TEST_ASSERT_EQUAL_UINT32(0, s_a.minimo);
    TEST_ASSERT_EQUAL_UINT32(0, s_a.maximo);
    TEST_ASSERT_TRUE(proximo(amostras_desvio(&s_a), 0.0f));
}

static void test_amostras_iguais_e_soma_grande(void)
{
    // 60 s a 200 kHz no fundo de escala: as somas passam de 32 bits.
    for (uint32_t i = 0; i < 12000000; i++) {
        amostras_adicionar(&s_a, 4095);
    }
    TEST_ASSERT_EQUAL_UINT32(4095, amostras_media(&s_a));
    TEST_ASSERT_TRUE(proximo(amostras_desvio(&s_a), 0.0f));
}

static void test_dispersao_com_soma_grande(void)
{
    for (uint32_t i = 0; i < 4000000; i++) {
        amostras_adicionar(&s_a, i % 2 == 0 ? 4090 : 4094);
    }
    TEST_ASSERT_EQUAL_UINT32(4092, amostras_media(&s_a));
    TEST_ASSERT_TRUE(proximo(amostras_desvio(&s_a), 2.0f));
}

void app_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_valores_conhecidos);
    RUN_TEST(test_media_arredonda);
    RUN_TEST(test_nenhuma_amostra);
    RUN_TEST(test_uma_amostra_zero);
    RUN_TEST(test_amostras_iguais_e_soma_grande);
    RUN_TEST(test_dispersao_com_soma_grande);
    exit(UNITY_END() == 0 ? 0 : 1);
}
