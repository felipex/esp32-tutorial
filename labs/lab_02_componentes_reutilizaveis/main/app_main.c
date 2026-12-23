#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "board_config.h"
#include "heartbeat.h"

static const char *TAG = APP_TAG;

void app_main(void)
{
    ESP_LOGI(TAG, "Lab 02 iniciado: componentes reutilizaveis");

    esp_err_t err = heartbeat_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar heartbeat: %s", esp_err_to_name(err));
        return;
    }

    ESP_LOGI(TAG, "Heartbeat configurado: periodo=%d ms, pulso=%d ms, pulsos=%d",
             CONFIG_HEARTBEAT_PERIOD_MS, CONFIG_HEARTBEAT_PULSE_MS, CONFIG_HEARTBEAT_PULSES);

    while (true) {
        heartbeat_process();
        vTaskDelay(pdMS_TO_TICKS(APP_LOOP_INTERVAL_MS));
    }
}
