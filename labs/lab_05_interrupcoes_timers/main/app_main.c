#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"
#include "estatistica.h"
#include "eventos.h"
#include "timers.h"

static const char *TAG = "LAB05";

static void relatar_intervalo(const char *nome, estatistica_t *e)
{
    const estatistica_resumo_t r = estatistica_ler_e_zerar(e);
    ESP_LOGI(TAG, "%-10s intervalo (us): min %lu | med %lu | max %lu | n=%lu", nome,
             (unsigned long)r.minimo, (unsigned long)r.media, (unsigned long)r.maximo,
             (unsigned long)r.amostras);
}

static void relatar_latencia(const char *nome, estatistica_t *e)
{
    const estatistica_resumo_t r = estatistica_ler_e_zerar(e);
    const float ciclos_por_us = (float)esp_rom_get_cpu_ticks_per_us();
    ESP_LOGI(TAG, "%-12s latencia (us): min %.2f | med %.2f | max %.2f | n=%lu", nome,
             r.minimo / ciclos_por_us, r.media / ciclos_por_us, r.maximo / ciclos_por_us,
             (unsigned long)r.amostras);
}

void app_main(void)
{
    ESP_LOGI(TAG, "Lab 05 iniciado: botao GPIO%d, autoteste GPIO%d, LED GPIO%d", BOTAO_GPIO,
             AUTOTESTE_GPIO, CONFIG_LED_DRIVER_GPIO);

    ESP_ERROR_CHECK(eventos_iniciar());
    ESP_ERROR_CHECK(timers_iniciar_esp_timer());

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(RELATORIO_MS));
        relatar_intervalo("GPTimer", &g_intervalo_gptimer);
        relatar_intervalo("esp_timer", &g_intervalo_esp_timer);
        relatar_latencia("borda->ISR", &g_latencia_isr);
        relatar_latencia("ISR->task", &g_latencia_task);
        ESP_LOGI(TAG, "Eventos perdidos (fila cheia): %lu", (unsigned long)eventos_perdidos());
    }
}
