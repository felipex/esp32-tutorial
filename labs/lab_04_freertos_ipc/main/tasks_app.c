#include <inttypes.h>
#include <stdbool.h>
#include <stdio.h>

#include "esp_log.h"
#include "esp_timer.h"

#include "board_config.h"
#include "pipeline.h"

static const char *TAG = "APP";

// Onda triangular entre 20000 e 24900 (ex.: milesimos de grau), so com inteiros.
static int32_t synthetic_value(uint32_t seq)
{
    uint32_t phase = seq % 100;
    return 20000 + 100 * (int32_t)(phase < 50 ? phase : 99 - phase);
}

void sensor_task(void *arg)
{
    const pipeline_t *p = arg;
    pipeline_wait_start(p);

    bool full = false;
    uint32_t seq = 0;
    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        const sample_t sample = {
            .seq = seq,
            .t_us = esp_timer_get_time(),
            .value = synthetic_value(seq),
        };
        seq++;

        // Timeout 0: o periodo do sensor vale mais que uma amostra.
        bool sent = xQueueSend(p->samples, &sample, 0) == pdTRUE;
        if (!sent && !full) {
            ESP_LOGW(TAG, "Fila cheia: descartando amostras (seq=%" PRIu32 ")", sample.seq);
            full = true;
        } else if (full && uxQueueSpacesAvailable(p->samples) >= QUEUE_REARM_SPACES) {
            full = false;
        }
        pipeline_stats_add(p, &(lab_stats_t) {.samples = 1, .samples_dropped = sent ? 0 : 1});

        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(SENSOR_PERIOD_MS));
    }
}

void processa_task(void *arg)
{
    const pipeline_t *p = arg;
    pipeline_wait_start(p);

    bool full = false;
    uint32_t frame_seq = 0;
    uint32_t count = 0;
    int32_t min = 0;
    int32_t max = 0;
    int64_t sum = 0;
    while (true) {
        sample_t sample;
        if (xQueueReceive(p->samples, &sample, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (PROCESSA_EXTRA_DELAY_MS > 0) {
            vTaskDelay(pdMS_TO_TICKS(PROCESSA_EXTRA_DELAY_MS));
        }

        if (count == 0 || sample.value < min) {
            min = sample.value;
        }
        if (count == 0 || sample.value > max) {
            max = sample.value;
        }
        sum += sample.value;
        if (++count < SAMPLES_PER_FRAME) {
            continue;
        }

        char frame[FRAME_MAX_LEN];
        int len = snprintf(frame, sizeof(frame),
                           "dev=lab04 seq=%" PRIu32 " t=%" PRId64 "ms n=%" PRIu32
                           " min=%" PRId32 " med=%" PRId32 " max=%" PRId32,
                           frame_seq, sample.t_us / 1000, count, min,
                           (int32_t)(sum / count), max);
        uint32_t this_seq = frame_seq++;
        count = 0;
        sum = 0;

        if (len < 0 || len >= (int)sizeof(frame)) {
            ESP_LOGE(TAG, "Quadro %" PRIu32 " nao coube em %u bytes", this_seq,
                     (unsigned)sizeof(frame));
            pipeline_stats_add(p, &(lab_stats_t) {.frames = 1, .frames_dropped = 1});
            continue;
        }

        // O item vai sem '\0': o ring buffer guarda o tamanho de cada quadro.
        bool sent = xRingbufferSend(p->frames, frame, (size_t)len, 0) == pdTRUE;
        if (!sent && !full) {
            ESP_LOGW(TAG, "Ring buffer cheio: descartando quadros (seq=%" PRIu32 ")", this_seq);
            full = true;
        } else if (full && xRingbufferGetCurFreeSize(p->frames) >= RING_REARM_BYTES) {
            full = false;
        }
        pipeline_stats_add(p, &(lab_stats_t) {.frames = 1, .frames_dropped = sent ? 0 : 1});
    }
}

void relatorio_task(void *arg)
{
    const pipeline_t *p = arg;
    pipeline_wait_start(p);

    TickType_t last_wake = xTaskGetTickCount();
    while (true) {
        xTaskDelayUntil(&last_wake, pdMS_TO_TICKS(RELATORIO_PERIOD_MS));

        lab_stats_t st;
        pipeline_stats_get(p, &st);
        bool link_up = (xEventGroupGetBits(p->events) & EVT_LINK_UP) != 0;

        ESP_LOGI(TAG, "amostras=%" PRIu32 " (descartadas %" PRIu32 ") quadros=%" PRIu32
                 " (descartados %" PRIu32 ", enviados %" PRIu32 ")",
                 st.samples, st.samples_dropped, st.frames, st.frames_dropped, st.frames_sent);
        // Em NOSPLIT, GetCurFreeSize e o maior item aceito agora, nao o total de bytes livres.
        ESP_LOGI(TAG, "enlace=%s fila=%u/%d ring_maior_item=%u B fichas=%u/%d",
                 link_up ? "ativo" : "inativo",
                 (unsigned)uxQueueMessagesWaiting(p->samples), SAMPLE_QUEUE_LEN,
                 (unsigned)xRingbufferGetCurFreeSize(p->frames),
                 (unsigned)uxSemaphoreGetCount(p->tx_tokens), TX_TOKENS_MAX);
        for (int i = 0; i < TASK_COUNT; i++) {
            ESP_LOGI(TAG, "  stack livre minima: %-9s %u B", pcTaskGetName(p->tasks[i]),
                     (unsigned)uxTaskGetStackHighWaterMark(p->tasks[i]));
        }
    }
}
