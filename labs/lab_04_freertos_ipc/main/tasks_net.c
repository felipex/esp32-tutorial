#include <stdbool.h>

#include "esp_log.h"

#include "board_config.h"
#include "pipeline.h"

static const char *TAG = "NET";

void net_tx_task(void *arg)
{
    const pipeline_t *p = arg;
    pipeline_wait_start(p);

    while (true) {
        size_t len = 0;
        char *frame = xRingbufferReceive(p->frames, &len, portMAX_DELAY);
        if (frame == NULL) {
            continue;
        }

        // Com o enlace inativo, o quadro fica retido aqui e o ring buffer absorve os proximos.
        xEventGroupWaitBits(p->events, EVT_LINK_UP, pdFALSE, pdTRUE, portMAX_DELAY);
        xSemaphoreTake(p->tx_tokens, portMAX_DELAY);

        ESP_LOGI(TAG, "TX %.*s", (int)len, frame);

        // Sem a devolucao, o espaco do item nunca volta a ficar livre.
        vRingbufferReturnItem(p->frames, frame);
        pipeline_stats_add(p, &(lab_stats_t) {.frames_sent = 1});
    }
}

void link_sim_task(void *arg)
{
    const pipeline_t *p = arg;
    pipeline_wait_start(p);

    bool link_up = true;
    uint32_t elapsed_ms = 0;
    xEventGroupSetBits(p->events, EVT_LINK_UP);
    ESP_LOGI(TAG, "Enlace ativo");

    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(TOKEN_PERIOD_MS));

        // Com o balde cheio o Give retorna pdFALSE: a ficha excedente e perdida de proposito.
        (void)xSemaphoreGive(p->tx_tokens);

        elapsed_ms += TOKEN_PERIOD_MS;
        if (elapsed_ms < (link_up ? LINK_UP_MS : LINK_DOWN_MS)) {
            continue;
        }
        elapsed_ms = 0;
        link_up = !link_up;
        if (link_up) {
            // Log antes do bit: net_tx tem prioridade maior e roda assim que ele e ligado.
            ESP_LOGI(TAG, "Enlace ativo");
            xEventGroupSetBits(p->events, EVT_LINK_UP);
        } else {
            xEventGroupClearBits(p->events, EVT_LINK_UP);
            ESP_LOGW(TAG, "Enlace inativo");
        }
    }
}
