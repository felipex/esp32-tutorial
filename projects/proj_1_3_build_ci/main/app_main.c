#include <stdint.h>
#include <stdio.h>

#include "esp_app_desc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "board_config.h"
#include "heartbeat.h"
#include "led_driver.h"

static const char *TAG = APP_TAG;

static void log_identidade(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();

    // esp_app_get_elf_sha256() trunca em CONFIG_APP_RETRIEVE_LEN_ELF_SHA; aqui o
    // hash sai completo para ser comparado com SHA256SUMS do artefato do CI.
    char sha[sizeof(desc->app_elf_sha256) * 2 + 1];
    for (size_t i = 0; i < sizeof(desc->app_elf_sha256); i++) {
        snprintf(&sha[i * 2], 3, "%02x", desc->app_elf_sha256[i]);
    }

    ESP_LOGI(TAG, "%s v%s | ESP-IDF %s | target %s",
             desc->project_name, desc->version, desc->idf_ver, CONFIG_IDF_TARGET);
    ESP_LOGI(TAG, "ELF SHA-256: %s", sha);
}

void app_main(void)
{
    log_identidade();

    const led_driver_config_t led_cfg = LED_DRIVER_DEFAULT_CONFIG();
    led_driver_handle_t led = NULL;
    esp_err_t err = led_driver_new(&led_cfg, &led);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao criar LED: %s", esp_err_to_name(err));
        return;
    }

    const heartbeat_config_t hb_cfg = HEARTBEAT_DEFAULT_CONFIG();
    heartbeat_handle_t hb = NULL;
    err = heartbeat_new(&hb_cfg, led, &hb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao criar heartbeat: %s", esp_err_to_name(err));
        led_driver_delete(led);
        return;
    }

    while (true) {
        uint32_t wait_ms = 0;
        err = heartbeat_process(hb, &wait_ms);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "heartbeat_process falhou: %s", esp_err_to_name(err));
        }

        // Dorme ate a proxima troca do LED; pelo menos 1 tick para nao girar em vazio.
        TickType_t ticks = pdMS_TO_TICKS(wait_ms);
        vTaskDelay(ticks > 0 ? ticks : 1);
    }
}
