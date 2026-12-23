#include "esp_err.h"
#include "esp_log.h"
#include "sdkconfig.h"

#include "cargas.h"
#include "sys_monitor.h"

static const char *TAG = "PROJ12";

void app_main(void)
{
    ESP_LOGI(TAG, "Projeto 1.2 iniciado: monitor de saude do sistema");

    const sys_monitor_config_t config = SYS_MONITOR_DEFAULT_CONFIG();
    esp_err_t err = sys_monitor_start(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao iniciar o monitor: %s", esp_err_to_name(err));
        return;
    }

#if CONFIG_PROJ12_CARGAS
    err = cargas_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao criar as cargas: %s", esp_err_to_name(err));
    }
#endif
    // Ao retornar, o IDF apaga a main_task: ela aparece como encerrada no relatorio.
}
