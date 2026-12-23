#include <stdint.h>
#include <stdlib.h>

#include "sys_monitor_calc.h"
#include "unity.h"

#define JANELA_US 1000000ULL

static sys_monitor_sample_t amostra(uint32_t id, uint64_t runtime_us, int8_t idle_core)
{
    return (sys_monitor_sample_t) { .id = id, .runtime_us = runtime_us, .core = -1, .idle_core = idle_core };
}

void setUp(void) {}
void tearDown(void) {}

static void test_uso_normal(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 500, -1) };
    sys_monitor_sample_t b[] = { amostra(1, 300500, -1) };
    sys_monitor_calc_compare(a, 1, b, 1, JANELA_US);
    TEST_ASSERT_EQUAL_UINT32(300, b[0].cpu_permille);
    TEST_ASSERT_FALSE(b[0].is_new);
    TEST_ASSERT_FALSE(a[0].ended);
}

static void test_carga_de_dois_nucleos(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 0, 0), amostra(2, 0, 1), amostra(3, 0, -1) };
    sys_monitor_sample_t b[] = { amostra(1, 950000, 0), amostra(2, 700000, 1), amostra(3, 300000, -1) };
    sys_monitor_calc_compare(a, 3, b, 3, JANELA_US);
    TEST_ASSERT_EQUAL_UINT32(50, sys_monitor_calc_core_load(b, 3, 0));
    TEST_ASSERT_EQUAL_UINT32(300, sys_monitor_calc_core_load(b, 3, 1));
}

static void test_nucleo_sem_idle_e_desconhecido(void)
{
    sys_monitor_sample_t b[] = { amostra(1, 0, 0), amostra(2, 0, -1) };
    b[0].cpu_permille = 1000;
    TEST_ASSERT_EQUAL_UINT32(0, sys_monitor_calc_core_load(b, 2, 0));
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, sys_monitor_calc_core_load(b, 2, 1));
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, sys_monitor_calc_core_load(b, 2, -1));
}

static void test_task_nova_e_encerrada(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 0, -1), amostra(2, 0, -1) };
    sys_monitor_sample_t b[] = { amostra(1, 10000, -1), amostra(3, 90000, -1) };
    sys_monitor_calc_compare(a, 2, b, 2, JANELA_US);
    TEST_ASSERT_FALSE(a[0].ended);
    TEST_ASSERT_TRUE(a[1].ended);
    TEST_ASSERT_FALSE(b[0].is_new);
    TEST_ASSERT_TRUE(b[1].is_new);
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, b[1].cpu_permille);
}

// Mesmo nome (e, no FreeRTOS, possivelmente mesmo handle), mas outro numero.
static void test_task_recriada_nao_herda_dados(void)
{
    sys_monitor_sample_t a[] = { amostra(7, 800000, -1) };
    sys_monitor_sample_t b[] = { amostra(8, 900000, -1) };
    a[0].stack_warned = true;
    sys_monitor_calc_compare(a, 1, b, 1, JANELA_US);
    TEST_ASSERT_TRUE(a[0].ended);
    TEST_ASSERT_TRUE(b[0].is_new);
    TEST_ASSERT_FALSE(b[0].stack_warned);
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, b[0].cpu_permille);
}

static void test_ordem_diferente_entre_coletas(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 100000, -1), amostra(2, 0, -1) };
    sys_monitor_sample_t b[] = { amostra(2, 400000, -1), amostra(1, 200000, -1) };
    a[0].stack_warned = true;
    sys_monitor_calc_compare(a, 2, b, 2, JANELA_US);
    TEST_ASSERT_EQUAL_UINT32(400, b[0].cpu_permille);
    TEST_ASSERT_EQUAL_UINT32(100, b[1].cpu_permille);
    TEST_ASSERT_FALSE(b[0].stack_warned);
    TEST_ASSERT_TRUE(b[1].stack_warned);
}

static void test_janela_zero(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 0, 0) };
    sys_monitor_sample_t b[] = { amostra(1, 10, 0) };
    sys_monitor_calc_compare(a, 1, b, 1, 0);
    TEST_ASSERT_FALSE(b[0].is_new);
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, b[0].cpu_permille);
    TEST_ASSERT_EQUAL_UINT32(SYS_MONITOR_CPU_UNKNOWN, sys_monitor_calc_core_load(b, 1, 0));
}

static void test_contador_atrasado_passa_de_100(void)
{
    sys_monitor_sample_t a[] = { amostra(1, 0, -1), amostra(2, 0, 0) };
    sys_monitor_sample_t b[] = { amostra(1, 1400000, -1), amostra(2, 1002000, 0) };
    sys_monitor_calc_compare(a, 2, b, 2, JANELA_US);
    TEST_ASSERT_EQUAL_UINT32(1400, b[0].cpu_permille);
    TEST_ASSERT_EQUAL_UINT32(0, sys_monitor_calc_core_load(b, 2, 0));
}

static void test_valores_acima_de_32_bits(void)
{
    const uint64_t base = 3ULL * UINT32_MAX;
    sys_monitor_sample_t a[] = { amostra(1, base, -1) };
    sys_monitor_sample_t b[] = { amostra(1, base + 2ULL * UINT32_MAX, -1) };
    sys_monitor_calc_compare(a, 1, b, 1, 4ULL * UINT32_MAX);
    TEST_ASSERT_EQUAL_UINT32(500, b[0].cpu_permille);
}

void app_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_uso_normal);
    RUN_TEST(test_carga_de_dois_nucleos);
    RUN_TEST(test_nucleo_sem_idle_e_desconhecido);
    RUN_TEST(test_task_nova_e_encerrada);
    RUN_TEST(test_task_recriada_nao_herda_dados);
    RUN_TEST(test_ordem_diferente_entre_coletas);
    RUN_TEST(test_janela_zero);
    RUN_TEST(test_contador_atrasado_passa_de_100);
    RUN_TEST(test_valores_acima_de_32_bits);
    int failures = UNITY_END();
    exit(failures == 0 ? 0 : 1);
}
