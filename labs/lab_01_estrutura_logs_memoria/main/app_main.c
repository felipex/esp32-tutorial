#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"

static const char *TAG = "LAB01";
static const char *TAG_DEMO = "LAB01_DEMO";

static const char *chip_model_name(esp_chip_model_t model)
{
    switch (model) {
    case CHIP_ESP32:
        return "ESP32";
    default:
        return "outro";
    }
}

static void log_chip_and_flash(void)
{
    esp_chip_info_t chip;
    esp_chip_info(&chip);

    ESP_LOGI(TAG, "Chip: %s, %u core(s), revisao %u.%u, features 0x%08" PRIx32,
             chip_model_name(chip.model), chip.cores,
             chip.revision / 100, chip.revision % 100, chip.features);

    uint32_t flash_size = 0;
    esp_err_t err = esp_flash_get_size(NULL, &flash_size);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao ler tamanho da flash: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Flash detectada: %" PRIu32 " MB", flash_size / (1024 * 1024));
    }
}

static void log_partitions(void)
{
    const esp_partition_t *factory = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, NULL);
    if (factory == NULL) {
        ESP_LOGE(TAG, "Particao factory nao encontrada");
    } else {
        ESP_LOGI(TAG, "Particao factory: offset 0x%08" PRIx32 ", tamanho %" PRIu32 " bytes",
                 factory->address, factory->size);
    }

    const esp_partition_t *nvs = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL);
    if (nvs == NULL) {
        ESP_LOGE(TAG, "Particao NVS nao encontrada");
    } else {
        ESP_LOGI(TAG, "Particao NVS: offset 0x%08" PRIx32 ", tamanho %" PRIu32 " bytes",
                 nvs->address, nvs->size);
    }
}

static void log_heap_snapshot(const char *label)
{
    multi_heap_info_t info;
    heap_caps_get_info(&info, MALLOC_CAP_8BIT);

    ESP_LOGI(TAG, "%s: livre=%u bytes, maior bloco=%u, minimo historico=%u, blocos livres=%u",
             label,
             (unsigned)info.total_free_bytes,
             (unsigned)info.largest_free_block,
             (unsigned)info.minimum_free_bytes,
             (unsigned)info.free_blocks);
}

static void demo_log_levels(void)
{
    ESP_LOGI(TAG, "Demonstracao de niveis (nivel atual da TAG=%s e INFO): E/W/I visiveis, D/V ocultos", TAG);

    ESP_LOGE(TAG_DEMO, "[E] Mensagem de erro (sempre visivel se nivel >= ERROR)");
    ESP_LOGW(TAG_DEMO, "[W] Mensagem de alerta");
    ESP_LOGI(TAG_DEMO, "[I] Mensagem informativa");
    ESP_LOGD(TAG_DEMO, "[D] Mensagem de debug (aparece apos ajustar o nivel da tag)");
    ESP_LOGV(TAG_DEMO, "[V] Mensagem verbose (aparece apos ajustar o nivel da tag)");

    // O nivel e por tag: apenas LAB01_DEMO e afetado.
    esp_log_level_set(TAG_DEMO, ESP_LOG_DEBUG);
    ESP_LOGI(TAG, "Nivel de %s alterado para DEBUG em runtime:", TAG_DEMO);
    ESP_LOGD(TAG_DEMO, "[D] Mensagem de debug visivel apos esp_log_level_set(..., DEBUG)");
    ESP_LOGV(TAG_DEMO, "[V] Mensagem verbose ainda oculta em DEBUG");

    esp_log_level_set(TAG_DEMO, ESP_LOG_VERBOSE);
    ESP_LOGI(TAG, "Nivel de %s alterado para VERBOSE em runtime:", TAG_DEMO);
    ESP_LOGV(TAG_DEMO, "[V] Mensagem verbose visivel apos esp_log_level_set(..., VERBOSE)");

    // Restaura o nivel padrao para nao poluir o laco periodico.
    esp_log_level_set(TAG_DEMO, ESP_LOG_INFO);
}

static void demo_heap_allocation(void)
{
    log_heap_snapshot("Heap antes da alocacao");

    void *buffer = heap_caps_malloc(APP_HEAP_DEMO_BUFFER_SIZE, MALLOC_CAP_8BIT);
    if (buffer == NULL) {
        ESP_LOGE(TAG, "Falha ao alocar %d bytes no heap", APP_HEAP_DEMO_BUFFER_SIZE);
        return;
    }

    log_heap_snapshot("Heap com buffer alocado");
    heap_caps_free(buffer);
    log_heap_snapshot("Heap apos liberar buffer");
}

void app_main(void)
{
    ESP_LOGI(TAG, "Lab 01 iniciado: estrutura, logs e memoria");

    log_chip_and_flash();
    log_partitions();
    log_heap_snapshot("Heap inicial");
    demo_log_levels();

    uint32_t cycle = 0;
    while (true) {
        log_heap_snapshot("Heap periodico");

        cycle++;
        if ((cycle % APP_HEAP_DEMO_EVERY_N_CYCLES) == 0) {
            ESP_LOGI(TAG, "Ciclo %" PRIu32 ": demonstrando alocacao temporaria de %d bytes",
                     cycle, APP_HEAP_DEMO_BUFFER_SIZE);
            demo_heap_allocation();
        }

        vTaskDelay(pdMS_TO_TICKS(APP_HEAP_INTERVAL_MS));
    }
}
