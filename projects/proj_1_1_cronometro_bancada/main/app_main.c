#include "esp_err.h"
#include "esp_log.h"

#include "cronometro.h"

static const char *TAG = "PROJ_1_1";

void app_main(void)
{
    ESP_LOGI(TAG, "Cronometro de bancada: lote de %d, limite de %d s", CONFIG_CRONO_LOTE,
             CONFIG_CRONO_LIMITE_S);
    ESP_ERROR_CHECK(cronometro_iniciar());
}
