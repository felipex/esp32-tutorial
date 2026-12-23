#include "esp_err.h"
#include "esp_log.h"

#include "pipeline.h"

static const char *TAG = "LAB04";

void app_main(void)
{
    ESP_LOGI(TAG, "Lab 04 iniciado: FreeRTOS e IPC");

    esp_err_t err = pipeline_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar o pipeline: %s", esp_err_to_name(err));
    }
    // Ao retornar, o IDF apaga a main_task; o pipeline segue nas proprias tasks.
}
