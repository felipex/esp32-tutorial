#include "heartbeat.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdlib.h>

#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "HEARTBEAT";

// Defaults invalidos no menuconfig quebram o build em vez de falhar na placa.
_Static_assert(2ULL * CONFIG_HEARTBEAT_PULSE_MS * CONFIG_HEARTBEAT_PULSES <= CONFIG_HEARTBEAT_PERIOD_MS,
               "Heartbeat: 2 * HEARTBEAT_PULSE_MS * HEARTBEAT_PULSES deve caber em HEARTBEAT_PERIOD_MS");

struct heartbeat {
    heartbeat_config_t config;
    led_driver_handle_t led;
    uint32_t cycle_start_ms;
    bool led_on;
};

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

esp_err_t heartbeat_new(const heartbeat_config_t *config, led_driver_handle_t led,
                        heartbeat_handle_t *ret_hb)
{
    ESP_RETURN_ON_FALSE(config && led && ret_hb, ESP_ERR_INVALID_ARG, TAG, "argumento nulo");
    ESP_RETURN_ON_ERROR(heartbeat_config_validate(config), TAG,
                        "config invalida: 2 x %" PRIu32 " ms x %" PRIu32 " pulsos excede %" PRIu32 " ms",
                        config->pulse_ms, config->pulses, config->period_ms);

    struct heartbeat *hb = calloc(1, sizeof(*hb));
    ESP_RETURN_ON_FALSE(hb, ESP_ERR_NO_MEM, TAG, "sem memoria para o heartbeat");
    hb->config = *config;
    hb->led = led;
    hb->cycle_start_ms = now_ms();
    hb->led_on = false;

    esp_err_t err = led_driver_off(led);
    if (err != ESP_OK) {
        free(hb);
        return err;
    }

    ESP_LOGI(TAG, "Heartbeat criado: periodo=%" PRIu32 " ms, pulso=%" PRIu32 " ms, pulsos=%" PRIu32,
             config->period_ms, config->pulse_ms, config->pulses);
    *ret_hb = hb;
    return ESP_OK;
}

esp_err_t heartbeat_delete(heartbeat_handle_t hb)
{
    ESP_RETURN_ON_FALSE(hb, ESP_ERR_INVALID_ARG, TAG, "handle nulo");
    esp_err_t err = led_driver_off(hb->led);
    free(hb);
    return err;
}

esp_err_t heartbeat_process(heartbeat_handle_t hb, uint32_t *ret_wait_ms)
{
    ESP_RETURN_ON_FALSE(hb, ESP_ERR_INVALID_ARG, TAG, "handle nulo");

    const uint32_t period = hb->config.period_ms;
    uint32_t elapsed = now_ms() - hb->cycle_start_ms;
    if (elapsed >= period) {
        // Reancora o inicio do ciclo: mantem a fase mesmo quando now_ms() da a volta.
        hb->cycle_start_ms += (elapsed / period) * period;
        elapsed %= period;
    }

    uint32_t wait_ms = 0;
    const bool on = heartbeat_pattern_eval(&hb->config, elapsed, &wait_ms);
    if (ret_wait_ms != NULL) {
        *ret_wait_ms = wait_ms;
    }

    if (on != hb->led_on) {
        ESP_RETURN_ON_ERROR(led_driver_set(hb->led, on), TAG, "falha ao atualizar LED");
        hb->led_on = on;
    }
    return ESP_OK;
}
