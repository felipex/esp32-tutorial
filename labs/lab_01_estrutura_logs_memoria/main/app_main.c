#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>

#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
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

static void log_app_info(void)
{
    const esp_app_desc_t *app = esp_app_get_description();

    char sha[APP_ELF_SHA_PRINT_LEN + 1];
    esp_app_get_elf_sha256(sha, sizeof(sha));

    ESP_LOGI(TAG, "App: %s v%s | IDF %s | build %s %s | ELF SHA %s",
             app->project_name, app->version, app->idf_ver, app->date, app->time, sha);
}

static const char *reset_reason_name(esp_reset_reason_t reason)
{
    switch (reason) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_EXT:       return "pino externo";
    case ESP_RST_SW:        return "software (esp_restart)";
    case ESP_RST_PANIC:     return "panic/excecao";
    case ESP_RST_INT_WDT:   return "watchdog de interrupcao";
    case ESP_RST_TASK_WDT:  return "watchdog de task";
    case ESP_RST_WDT:       return "outro watchdog";
    case ESP_RST_DEEPSLEEP: return "saida de deep sleep";
    case ESP_RST_BROWNOUT:  return "brownout (queda de tensao)";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "desconhecido/outro";
    }
}

static void log_reset_reason(void)
{
    esp_reset_reason_t reason = esp_reset_reason();

    switch (reason) {
    case ESP_RST_PANIC:
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
    case ESP_RST_BROWNOUT:
        ESP_LOGW(TAG, "Motivo do reset: %s (%d) -- reset anormal, investigar",
                 reset_reason_name(reason), (int)reason);
        break;
    default:
        ESP_LOGI(TAG, "Motivo do reset: %s (%d)", reset_reason_name(reason), (int)reason);
        break;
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
    esp_partition_iterator_t it = esp_partition_find(
        ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, NULL);
    if (it == NULL) {
        ESP_LOGE(TAG, "Nenhuma particao encontrada");
        return;
    }

    ESP_LOGI(TAG, "Tabela de particoes:");
    ESP_LOGI(TAG, "  %-10s %-4s %-7s %-10s %s", "label", "tipo", "subtipo", "offset", "tamanho");

    unsigned count = 0;
    for (; it != NULL; it = esp_partition_next(it)) {
        const esp_partition_t *p = esp_partition_get(it);
        ESP_LOGI(TAG, "  %-10s %-4s 0x%02x    0x%08" PRIx32 " %" PRIu32 " bytes (%" PRIu32 " KB)",
                 p->label,
                 p->type == ESP_PARTITION_TYPE_APP ? "app" : "data",
                 (unsigned)p->subtype, p->address, p->size, p->size / 1024);
        count++;
    }
    // Ao chegar ao fim, esp_partition_next() ja liberou o iterador e retornou NULL.
    // release(NULL) e seguro e protege o caso de o laco ganhar um break no futuro.
    esp_partition_iterator_release(it);

    ESP_LOGI(TAG, "Total: %u particao(oes)", count);
}

static void log_heap_by_caps(void)
{
    static const struct {
        uint32_t caps;
        const char *name;
    } regions[] = {
        { MALLOC_CAP_8BIT,     "8BIT (DRAM, acesso por byte)" },
        { MALLOC_CAP_INTERNAL, "INTERNAL (SRAM interna)" },
        { MALLOC_CAP_DMA,      "DMA (acessivel por DMA)" },
        { MALLOC_CAP_EXEC,     "EXEC (IRAM, executavel)" },
    };

    ESP_LOGI(TAG, "Heap por capacidade:");
    for (size_t i = 0; i < sizeof(regions) / sizeof(regions[0]); i++) {
        ESP_LOGI(TAG, "  %-30s livre=%6u / total=%6u bytes",
                 regions[i].name,
                 (unsigned)heap_caps_get_free_size(regions[i].caps),
                 (unsigned)heap_caps_get_total_size(regions[i].caps));
    }

    // Usa printf internamente: chamar só no boot, nunca em laço rápido.
    ESP_LOGI(TAG, "Detalhe das regioes internas (heap_caps_print_heap_info):");
    heap_caps_print_heap_info(MALLOC_CAP_INTERNAL);
}

static void log_heap_snapshot(const char *label)
{
    multi_heap_info_t info;
    heap_caps_get_info(&info, MALLOC_CAP_8BIT);

    // No ESP-IDF a pilha é medida em bytes (StackType_t = uint8_t).
    UBaseType_t stack_free = uxTaskGetStackHighWaterMark(NULL);

    ESP_LOGI(TAG, "%s: livre=%u bytes, maior bloco=%u, minimo historico=%u, blocos livres=%u, "
             "pilha main livre (min)=%u bytes",
             label,
             (unsigned)info.total_free_bytes,
             (unsigned)info.largest_free_block,
             (unsigned)info.minimum_free_bytes,
             (unsigned)info.free_blocks,
             (unsigned)stack_free);
}

static void demo_log_levels(void)
{
    ESP_LOGI(TAG, "Demonstracao de niveis: padrao INFO, entao E/W/I aparecem e D/V ficam ocultos");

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

    if (heap_caps_check_integrity_all(true)) {
        ESP_LOGI(TAG, "Integridade do heap: OK");
    } else {
        ESP_LOGE(TAG, "Integridade do heap: CORROMPIDO (detalhes acima)");
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "Lab 01 iniciado: estrutura, logs e memoria");

    log_app_info();
    log_reset_reason();
    log_chip_and_flash();
    log_partitions();
    log_heap_by_caps();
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
