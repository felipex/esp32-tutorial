#include "heartbeat.h"

#include <stdbool.h>
#include <stdint.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "led_driver.h"
#include "sdkconfig.h"

static const char *TAG = "HEARTBEAT";

static uint32_t s_cycle_start_ms;
static bool s_led_on;
static bool s_initialized;

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

esp_err_t heartbeat_init(void)
{
    const uint64_t active_ms = (uint64_t)CONFIG_HEARTBEAT_PULSE_MS * 2ULL *
                               (uint64_t)CONFIG_HEARTBEAT_PULSES;
    if (active_ms > CONFIG_HEARTBEAT_PERIOD_MS) {
        ESP_LOGE(TAG, "Configuracao invalida: pulsos e pausas (%llu ms) excedem o periodo (%d ms)",
                 (unsigned long long)active_ms, CONFIG_HEARTBEAT_PERIOD_MS);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = led_driver_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao inicializar LED: %s", esp_err_to_name(err));
        return err;
    }

    s_cycle_start_ms = now_ms();
    s_led_on = false;
    s_initialized = true;

    ESP_LOGI(TAG, "Heartbeat iniciado: periodo=%d ms, pulso=%d ms, pulsos=%d",
             CONFIG_HEARTBEAT_PERIOD_MS, CONFIG_HEARTBEAT_PULSE_MS, CONFIG_HEARTBEAT_PULSES);
    return ESP_OK;
}

void heartbeat_process(void)
{
    if (!s_initialized) {
        return;
    }

    const uint32_t period_ms = CONFIG_HEARTBEAT_PERIOD_MS;
    const uint32_t pulse_ms = CONFIG_HEARTBEAT_PULSE_MS;
    const uint32_t pulses = CONFIG_HEARTBEAT_PULSES;
    const uint32_t slot_ms = pulse_ms * 2U;
    const uint32_t active_ms = pulses * slot_ms;

    uint32_t elapsed = now_ms() - s_cycle_start_ms;
    if (elapsed >= period_ms) {
        uint32_t cycles = elapsed / period_ms;
        s_cycle_start_ms += cycles * period_ms;
        elapsed %= period_ms;
    }

    bool on = false;
    if (elapsed < active_ms) {
        uint32_t phase = elapsed % slot_ms;
        on = phase < pulse_ms;
    }

    if (on != s_led_on) {
        esp_err_t err = led_driver_set(on);
        if (err == ESP_OK) {
            s_led_on = on;
        } else {
            ESP_LOGW(TAG, "Falha ao atualizar LED: %s", esp_err_to_name(err));
        }
    }
}
