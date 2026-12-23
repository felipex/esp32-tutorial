#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"

static const char *TAG = "LAB03";

static void log_environment(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();

    ESP_LOGI(TAG, "Lab 03 iniciado: ambientes isolados (EIM + Docker)");
    ESP_LOGI(TAG, "ESP-IDF de compilacao: v%d.%d.%d (%s)",
             ESP_IDF_VERSION_MAJOR, ESP_IDF_VERSION_MINOR, ESP_IDF_VERSION_PATCH,
             esp_get_idf_version());
    ESP_LOGI(TAG, "Target: %s | Projeto: %s | Versao do app: %s",
             CONFIG_IDF_TARGET, desc->project_name, desc->version);
    ESP_LOGI(TAG, "Build: %s %s | IDF gravado no app: %s",
             desc->date, desc->time, desc->idf_ver);
}

static void demo_cjson(void)
{
    const size_t len = strlen(APP_JSON_SAMPLE) + 1;
    char *buffer = malloc(len);
    if (buffer == NULL) {
        ESP_LOGE(TAG, "Falha ao alocar %u bytes para o JSON", (unsigned)len);
        return;
    }
    memcpy(buffer, APP_JSON_SAMPLE, len);

    cJSON *root = cJSON_Parse(buffer);
    free(buffer);
    if (root == NULL) {
        ESP_LOGE(TAG, "Falha ao parsear o JSON de exemplo");
        return;
    }

    const cJSON *modo = cJSON_GetObjectItemCaseSensitive(root, "modo");
    const cJSON *versao = cJSON_GetObjectItemCaseSensitive(root, "versao");
    const cJSON *detalhes = cJSON_GetObjectItemCaseSensitive(root, "detalhes");
    const cJSON *build = (detalhes != NULL)
        ? cJSON_GetObjectItemCaseSensitive(detalhes, "build")
        : NULL;

    bool ok = cJSON_IsString(modo) && modo->valuestring != NULL
        && cJSON_IsNumber(versao)
        && cJSON_IsString(build) && build->valuestring != NULL;

    if (!ok) {
        ESP_LOGE(TAG, "JSON de exemplo fora do formato esperado");
    } else {
        ESP_LOGI(TAG, "cJSON (espressif/cjson): modo=%s versao=%d detalhes.build=%s",
                 modo->valuestring, (int)versao->valuedouble, build->valuestring);
    }

    cJSON_Delete(root);
}

void app_main(void)
{
    log_environment();
    demo_cjson();

    uint32_t cycle = 0;
    while (true) {
        cycle++;
        ESP_LOGI(TAG, "Ciclo %" PRIu32 ": heap livre=%" PRIu32 " bytes",
                 cycle, esp_get_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(APP_LOG_INTERVAL_MS));
    }
}
