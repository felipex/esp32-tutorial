#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "heartbeat_pattern.h"
#include "unity.h"

// Padrao de referencia: ciclo de 2000 ms, 2 pulsos de 120 ms.
// Linha do tempo: 0-119 aceso | 120-239 apagado | 240-359 aceso | 360-1999 apagado.
static const heartbeat_config_t CFG = { .period_ms = 2000, .pulse_ms = 120, .pulses = 2 };

static void assert_state(uint32_t t, bool expected_on, uint32_t expected_next)
{
    uint32_t next = 0;
    bool on = heartbeat_pattern_eval(&CFG, t, &next);
    char msg[48];
    snprintf(msg, sizeof(msg), "t=%u ms", (unsigned)t);
    TEST_ASSERT_EQUAL_MESSAGE(expected_on, on, msg);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_next, next, msg);
}

void setUp(void) {}
void tearDown(void) {}

static void test_inicio_do_ciclo_acende(void)
{
    assert_state(0, true, 120);
}

static void test_bordas_do_primeiro_pulso(void)
{
    assert_state(119, true, 1);
    assert_state(120, false, 120);
    assert_state(239, false, 1);
}

static void test_segundo_pulso(void)
{
    assert_state(240, true, 120);
    assert_state(359, true, 1);
}

static void test_apos_ultimo_pulso_espera_fim_do_ciclo(void)
{
    assert_state(360, false, 1640);
    assert_state(1999, false, 1);
}

static void test_tempo_alem_do_periodo_usa_modulo(void)
{
    assert_state(2000, true, 120);
    assert_state(2000 * 7 + 250, true, 110);
}

static void test_pulsos_ocupando_todo_o_periodo(void)
{
    const heartbeat_config_t full = { .period_ms = 400, .pulse_ms = 100, .pulses = 2 };
    uint32_t next = 0;
    TEST_ASSERT_FALSE(heartbeat_pattern_eval(&full, 300, &next));
    TEST_ASSERT_EQUAL_UINT32(100, next);
}

static void test_ms_to_next_e_opcional(void)
{
    TEST_ASSERT_TRUE(heartbeat_pattern_eval(&CFG, 10, NULL));
}

static void test_validacao_de_config(void)
{
    TEST_ASSERT_EQUAL(ESP_OK, heartbeat_config_validate(&CFG));

    const heartbeat_config_t exato = { .period_ms = 480, .pulse_ms = 120, .pulses = 2 };
    TEST_ASSERT_EQUAL(ESP_OK, heartbeat_config_validate(&exato));

    const heartbeat_config_t excede = { .period_ms = 2000, .pulse_ms = 120, .pulses = 10 };
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, heartbeat_config_validate(&excede));

    const heartbeat_config_t zero = { .period_ms = 2000, .pulse_ms = 0, .pulses = 2 };
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, heartbeat_config_validate(&zero));

    const heartbeat_config_t enorme = { .period_ms = 60000, .pulse_ms = UINT32_MAX, .pulses = 10 };
    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, heartbeat_config_validate(&enorme));

    TEST_ASSERT_EQUAL(ESP_ERR_INVALID_ARG, heartbeat_config_validate(NULL));
}

void app_main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_inicio_do_ciclo_acende);
    RUN_TEST(test_bordas_do_primeiro_pulso);
    RUN_TEST(test_segundo_pulso);
    RUN_TEST(test_apos_ultimo_pulso_espera_fim_do_ciclo);
    RUN_TEST(test_tempo_alem_do_periodo_usa_modulo);
    RUN_TEST(test_pulsos_ocupando_todo_o_periodo);
    RUN_TEST(test_ms_to_next_e_opcional);
    RUN_TEST(test_validacao_de_config);
    int failures = UNITY_END();
    exit(failures == 0 ? 0 : 1);
}
