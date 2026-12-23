#include "pipeline.h"

#include "esp_log.h"

#include "board_config.h"

static const char *TAG = "PIPELINE";

typedef struct {
    TaskFunction_t fn;
    const char *name;
    uint32_t stack;
    UBaseType_t prio;
    BaseType_t core;
} task_def_t;

static const task_def_t s_task_defs[TASK_COUNT] = {
    [TASK_SENSOR]    = {sensor_task, "sensor", SENSOR_STACK, SENSOR_PRIO, APP_CORE},
    [TASK_PROCESSA]  = {processa_task, "processa", PROCESSA_STACK, PROCESSA_PRIO, APP_CORE},
    [TASK_RELATORIO] = {relatorio_task, "relatorio", RELATORIO_STACK, RELATORIO_PRIO, APP_CORE},
    [TASK_NET_TX]    = {net_tx_task, "net_tx", NET_TX_STACK, NET_TX_PRIO, NET_CORE},
    [TASK_LINK_SIM]  = {link_sim_task, "link_sim", LINK_SIM_STACK, LINK_SIM_PRIO, NET_CORE},
};

static pipeline_t s_pipeline;
static lab_stats_t s_stats;

static void pipeline_cleanup(pipeline_t *p)
{
    // Tasks primeiro: elas estao bloqueadas no event group, sem nenhum recurso tomado.
    for (int i = 0; i < TASK_COUNT; i++) {
        if (p->tasks[i] != NULL) {
            vTaskDelete(p->tasks[i]);
        }
    }
    if (p->samples != NULL) {
        vQueueDelete(p->samples);
    }
    if (p->frames != NULL) {
        vRingbufferDelete(p->frames);
    }
    if (p->tx_tokens != NULL) {
        vSemaphoreDelete(p->tx_tokens);
    }
    if (p->stats_mutex != NULL) {
        vSemaphoreDelete(p->stats_mutex);
    }
    if (p->events != NULL) {
        vEventGroupDelete(p->events);
    }
    *p = (pipeline_t) {0};
}

esp_err_t pipeline_start(void)
{
    pipeline_t *p = &s_pipeline;

    p->samples = xQueueCreate(SAMPLE_QUEUE_LEN, sizeof(sample_t));
    p->frames = xRingbufferCreate(FRAME_RING_BYTES, RINGBUF_TYPE_NOSPLIT);
    p->tx_tokens = xSemaphoreCreateCounting(TX_TOKENS_MAX, TX_TOKENS_MAX);
    p->stats_mutex = xSemaphoreCreateMutex();
    p->events = xEventGroupCreate();
    if (p->samples == NULL || p->frames == NULL || p->tx_tokens == NULL ||
        p->stats_mutex == NULL || p->events == NULL) {
        ESP_LOGE(TAG, "Sem memoria para os objetos de IPC");
        pipeline_cleanup(p);
        return ESP_ERR_NO_MEM;
    }

    for (int i = 0; i < TASK_COUNT; i++) {
        const task_def_t *def = &s_task_defs[i];
        if (xTaskCreatePinnedToCore(def->fn, def->name, def->stack, p, def->prio,
                                    &p->tasks[i], def->core) != pdPASS) {
            ESP_LOGE(TAG, "Sem memoria para a task %s", def->name);
            p->tasks[i] = NULL;
            pipeline_cleanup(p);
            return ESP_ERR_NO_MEM;
        }
    }

    ESP_LOGI(TAG, "%d tasks criadas; largada", TASK_COUNT);
    xEventGroupSetBits(p->events, EVT_START);
    return ESP_OK;
}

void pipeline_wait_start(const pipeline_t *p)
{
    // Sem limpar o bit: a largada e um estado visto por todas as tasks.
    xEventGroupWaitBits(p->events, EVT_START, pdFALSE, pdTRUE, portMAX_DELAY);
}

void pipeline_stats_add(const pipeline_t *p, const lab_stats_t *delta)
{
    xSemaphoreTake(p->stats_mutex, portMAX_DELAY);
    s_stats.samples += delta->samples;
    s_stats.samples_dropped += delta->samples_dropped;
    s_stats.frames += delta->frames;
    s_stats.frames_dropped += delta->frames_dropped;
    s_stats.frames_sent += delta->frames_sent;
    xSemaphoreGive(p->stats_mutex);
}

void pipeline_stats_get(const pipeline_t *p, lab_stats_t *out)
{
    xSemaphoreTake(p->stats_mutex, portMAX_DELAY);
    *out = s_stats;
    xSemaphoreGive(p->stats_mutex);
}
