#pragma once

#include "esp_err.h"
#include "estatistica.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** Intervalo medido entre callbacks consecutivos, em us. */
extern estatistica_t g_intervalo_gptimer;
extern estatistica_t g_intervalo_esp_timer;

/**
 * @brief Cria e inicia o GPTimer periodico.
 *
 * A ISR fica no nucleo de quem chama esta funcao.
 *
 * @param task_autoteste  notificada a cada ALARMES_POR_AUTOTESTE alarmes
 */
esp_err_t timers_iniciar_gptimer(TaskHandle_t task_autoteste);

/** @brief Cria e inicia os esp_timers periodicos (medicao e carga opcional). */
esp_err_t timers_iniciar_esp_timer(void);
