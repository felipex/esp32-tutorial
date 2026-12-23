#include "cargas.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"

static const char *TAG = "CARGAS";

static void carga_cpu_task(void *arg)
{
    TickType_t ultimo = xTaskGetTickCount();
    while (true) {
        const int64_t fim = esp_timer_get_time() + CARGA_CPU_OCUPADO_MS * 1000LL;
        while (esp_timer_get_time() < fim) {
        }
        xTaskDelayUntil(&ultimo, pdMS_TO_TICKS(CARGA_CPU_PERIODO_MS));
    }
}

static __attribute__((noinline)) void ocupa_stack(size_t bytes)
{
    volatile uint8_t area[bytes];
    for (size_t i = 0; i < bytes; i++) {
        area[i] = (uint8_t)i;
    }
    (void)area[0];
}

static void carga_stack_task(void *arg)
{
    size_t bytes = 0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(CARGA_STACK_INTERVALO_MS));
        const size_t folga = uxTaskGetStackHighWaterMark(NULL);
        if (folga > CARGA_STACK_FOLGA_FINAL) {
            // Nunca avanca alem da folga atual, entao nao ha risco de estouro.
            const size_t resto = folga - CARGA_STACK_FOLGA_FINAL;
            bytes += (resto < CARGA_STACK_DEGRAU_BYTES) ? resto : CARGA_STACK_DEGRAU_BYTES;
            ocupa_stack(bytes);
        }
    }
}

static void efemera_task(void *arg)
{
    vTaskDelay(pdMS_TO_TICKS(EFEMERA_VIDA_MS));
    vTaskDelete(NULL);
}

static void carga_heap_task(void *arg)
{
    void *blocos[CARGA_HEAP_BLOCOS];
    while (true) {
        if (xTaskCreatePinnedToCore(efemera_task, "efemera", EFEMERA_STACK, NULL, EFEMERA_PRIO, NULL,
                                    REDE_CORE) != pdPASS) {
            ESP_LOGW(TAG, "sem memoria para a task efemera");
        }
        for (size_t i = 0; i < CARGA_HEAP_BLOCOS; i++) {
            blocos[i] = malloc(CARGA_HEAP_BLOCO_BYTES);
            if (blocos[i] != NULL) {
                memset(blocos[i], 0xA5, CARGA_HEAP_BLOCO_BYTES);
            } else {
                ESP_LOGW(TAG, "sem memoria para o bloco %u", (unsigned)i);
            }
            vTaskDelay(pdMS_TO_TICKS(CARGA_HEAP_PASSO_MS));
        }
        for (size_t i = 0; i < CARGA_HEAP_BLOCOS; i++) {
            free(blocos[i]);
        }
    }
}

esp_err_t cargas_start(void)
{
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(carga_cpu_task, "carga_cpu", CARGA_CPU_STACK, NULL,
                                                CARGA_CPU_PRIO, NULL, APP_CORE) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "falha ao criar carga_cpu");
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(carga_stack_task, "carga_stack", CARGA_STACK_STACK, NULL,
                                                CARGA_STACK_PRIO, NULL, APP_CORE) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "falha ao criar carga_stack");
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(carga_heap_task, "carga_heap", CARGA_HEAP_STACK, NULL,
                                                CARGA_HEAP_PRIO, NULL, REDE_CORE) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "falha ao criar carga_heap");
    return ESP_OK;
}
