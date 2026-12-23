#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

#include "board_config.h"

static const char *TAG = "LAB03";

static void log_environment(void)
{
    const esp_app_desc_t *desc = esp_app_get_description();

    char sha[APP_ELF_SHA_PRINT_LEN + 1];
    esp_app_get_elf_sha256(sha, sizeof(sha));

    ESP_LOGI(TAG, "Lab 03 iniciado: ambientes isolados (EIM + Docker)");
    ESP_LOGI(TAG, "ESP-IDF de compilacao: v%d.%d.%d (%s)",
             ESP_IDF_VERSION_MAJOR, ESP_IDF_VERSION_MINOR, ESP_IDF_VERSION_PATCH,
             esp_get_idf_version());
    ESP_LOGI(TAG, "Target: %s | Projeto: %s | Versao do app: %s | ELF SHA %s",
             CONFIG_IDF_TARGET, desc->project_name, desc->version, sha);

#ifdef CONFIG_APP_REPRODUCIBLE_BUILD
    // Sem data/hora nem caminhos no binario: o mesmo codigo gera o mesmo SHA em qualquer maquina.
    ESP_LOGI(TAG, "Build reproduzivel: SIM (data/hora omitidas) | IDF gravado no app: %s",
             desc->idf_ver);
#else
    ESP_LOGW(TAG, "Build reproduzivel: NAO | Build: %s %s | IDF gravado no app: %s",
             desc->date, desc->time, desc->idf_ver);
#endif
}

static void demo_cjson(void)
{
    // cJSON_Parse aceita const char*; a arvore e alocada pelo cJSON e liberada com cJSON_Delete.
    cJSON *root = cJSON_Parse(APP_JSON_SAMPLE);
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
                 modo->valuestring, versao->valueint, build->valuestring);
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
