#include "sys_monitor.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#if !configUSE_TRACE_FACILITY
#error "sys_monitor precisa de CONFIG_FREERTOS_USE_TRACE_FACILITY=y no sdkconfig.defaults do projeto"
#endif

#define HEAP_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
#define PERIOD_MIN_MS 1000U
#define PERIOD_MAX_MS 3600000U
#define STACK_MIN_BYTES 2048U

_Static_assert(portNUM_PROCESSORS <= SYS_MONITOR_MAX_CORES, "sys_monitor: ajuste SYS_MONITOR_MAX_CORES");

static const char *TAG = "SYS_MONITOR";

typedef struct {
    sys_monitor_sample_t *samples;
    size_t count;  // 0: coleta invalida, nao serve de base
    uint64_t time_us;
} snapshot_t;

typedef struct {
    sys_monitor_config_t config;
    TaskHandle_t task;
    TaskStatus_t *status;
    snapshot_t snap[2];
    bool heap_warned;
} monitor_t;

static monitor_t *s_monitor;

// Estaticos e nunca apagados: get_summary() pode concorrer com stop().
static StaticSemaphore_t s_lock_buf;
static StaticSemaphore_t s_done_buf;
static SemaphoreHandle_t s_lock;
static SemaphoreHandle_t s_done;
static sys_monitor_summary_t s_summary;
static bool s_summary_valid;

static void publish(const sys_monitor_summary_t *summary)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_summary_valid = (summary != NULL);
    if (summary != NULL) {
        s_summary = *summary;
    }
    xSemaphoreGive(s_lock);
}

static int8_t idle_core_of(TaskHandle_t task)
{
    for (int core = 0; core < portNUM_PROCESSORS; core++) {
        if (task == xTaskGetIdleTaskHandleForCore(core)) {
            return (int8_t)core;
        }
    }
    return -1;
}

static int8_t fixed_core_of(const TaskStatus_t *status)
{
#if configTASKLIST_INCLUDE_COREID
    return (status->xCoreID == tskNO_AFFINITY) ? -1 : (int8_t)status->xCoreID;
#else
    (void)status;
    return -1;
#endif
}

// Devolve a duracao da chamada ao FreeRTOS, em us.
static uint32_t collect(monitor_t *m, snapshot_t *snap)
{
    configRUN_TIME_COUNTER_TYPE total = 0;
    const int64_t begin = esp_timer_get_time();
    snap->count = uxTaskGetSystemState(m->status, m->config.max_tasks, &total);
    const int64_t end = esp_timer_get_time();

#if CONFIG_SYS_MONITOR_CPU_USAGE
    snap->time_us = total;  // lido na mesma secao critica que os contadores
#else
    snap->time_us = (uint64_t)end;
#endif

    // Nomes primeiro: o ponteiro deixa de valer se a task for apagada.
    for (size_t i = 0; i < snap->count; i++) {
        snap->samples[i] = (sys_monitor_sample_t) { 0 };
        strlcpy(snap->samples[i].name, m->status[i].pcTaskName, SYS_MONITOR_NAME_LEN);
    }
    for (size_t i = 0; i < snap->count; i++) {
        const TaskStatus_t *status = &m->status[i];
        sys_monitor_sample_t *sample = &snap->samples[i];
        sample->id = status->xTaskNumber;
        sample->runtime_us = status->ulRunTimeCounter;
        sample->stack_free = status->usStackHighWaterMark;
        sample->priority = (uint8_t)status->uxCurrentPriority;
        sample->core = fixed_core_of(status);
        sample->idle_core = idle_core_of(status->xHandle);
    }
    return (uint32_t)(end - begin);
}

static void format_permille(char *buf, size_t len, uint32_t permille)
{
    if (permille == SYS_MONITOR_CPU_UNKNOWN) {
        strlcpy(buf, "--", len);
    } else {
        snprintf(buf, len, "%" PRIu32 ".%" PRIu32, permille / 10U, permille % 10U);
    }
}

static void log_tasks(const snapshot_t *prev, const snapshot_t *cur)
{
    ESP_LOGI(TAG, "%-15s nucleo prio  cpu %%  folga stack", "task");
    for (size_t i = 0; i < cur->count; i++) {
        const sys_monitor_sample_t *s = &cur->samples[i];
        char core[5] = "-";
        char cpu[12];
        if (s->core >= 0) {
            snprintf(core, sizeof(core), "%d", s->core);
        }
        format_permille(cpu, sizeof(cpu), s->cpu_permille);
        ESP_LOGI(TAG, "%-15s %6s %4u %6s %12" PRIu32 "%s", s->name, core, (unsigned)s->priority, cpu,
                 s->stack_free, s->is_new ? "  (nova)" : "");
    }
    for (size_t i = 0; i < prev->count; i++) {
        if (prev->samples[i].ended) {
            ESP_LOGI(TAG, "%-15s (encerrada)", prev->samples[i].name);
        }
    }
}

static void check_limits(monitor_t *m, snapshot_t *cur, const sys_monitor_summary_t *summary)
{
    const uint32_t stack_limit = m->config.stack_warn_bytes;
    for (size_t i = 0; i < cur->count; i++) {
        sys_monitor_sample_t *s = &cur->samples[i];
        if (s->stack_free < stack_limit && !s->stack_warned) {
            s->stack_warned = true;
            ESP_LOGW(TAG, "stack de %s com folga de %" PRIu32 " bytes (limite %" PRIu32 ")", s->name,
                     s->stack_free, stack_limit);
        }
    }

    const bool heap_low = summary->heap_free < m->config.heap_warn_bytes;
    if (heap_low && !m->heap_warned) {
        ESP_LOGW(TAG, "heap livre em %" PRIu32 " bytes (limite %" PRIu32 ")", summary->heap_free,
                 m->config.heap_warn_bytes);
    }
    m->heap_warned = heap_low;
}

static void fill_tasks(sys_monitor_summary_t *summary, const snapshot_t *cur)
{
    summary->tasks_valid = true;
    summary->task_count = cur->count;
    for (int core = 0; core < SYS_MONITOR_MAX_CORES; core++) {
        summary->core_load_permille[core] = sys_monitor_calc_core_load(cur->samples, cur->count, core);
    }
    summary->min_stack_free = UINT32_MAX;
    for (size_t i = 0; i < cur->count; i++) {
        if (cur->samples[i].stack_free < summary->min_stack_free) {
            summary->min_stack_free = cur->samples[i].stack_free;
            strlcpy(summary->min_stack_task, cur->samples[i].name, SYS_MONITOR_NAME_LEN);
        }
    }
}

static void run_window(monitor_t *m, snapshot_t *prev, snapshot_t *cur)
{
    const uint32_t collect_us = collect(m, cur);
    const uint64_t window_us = cur->time_us - prev->time_us;

    multi_heap_info_t heap;
    heap_caps_get_info(&heap, HEAP_CAPS);
    sys_monitor_summary_t summary = {
        .window_ms = (uint32_t)(window_us / 1000U),
        .heap_free = heap.total_free_bytes,
        .heap_min_free = heap.minimum_free_bytes,
        .heap_largest_block = heap.largest_free_block,
        .collect_us = collect_us,
        .core_load_permille = { SYS_MONITOR_CPU_UNKNOWN, SYS_MONITOR_CPU_UNKNOWN },
    };

    const bool comparable = prev->count > 0 && cur->count > 0;
    if (comparable) {
#if CONFIG_SYS_MONITOR_CPU_USAGE
        const uint64_t cpu_window_us = window_us;
#else
        const uint64_t cpu_window_us = 0;
#endif
        sys_monitor_calc_compare(prev->samples, prev->count, cur->samples, cur->count, cpu_window_us);
        fill_tasks(&summary, cur);
    }

    ESP_LOGI(TAG, "janela %" PRIu32 " ms | coleta %" PRIu32 " us | tasks %u", summary.window_ms,
             summary.collect_us, (unsigned)uxTaskGetNumberOfTasks());
    ESP_LOGI(TAG, "heap livre %" PRIu32 " | minimo %" PRIu32 " | maior bloco %" PRIu32,
             summary.heap_free, summary.heap_min_free, summary.heap_largest_block);
    if (cur->count == 0) {
        ESP_LOGW(TAG, "%u tasks excedem o limite de %" PRIu32 ": aumente SYS_MONITOR_MAX_TASKS",
                 (unsigned)uxTaskGetNumberOfTasks(), m->config.max_tasks);
    }
    if (comparable) {
#if CONFIG_SYS_MONITOR_CPU_USAGE
        for (int core = 0; core < portNUM_PROCESSORS; core++) {
            char load[12];
            format_permille(load, sizeof(load), summary.core_load_permille[core]);
            ESP_LOGI(TAG, "carga Core %d: %s %%", core, load);
        }
#endif
        log_tasks(prev, cur);
    }
    check_limits(m, cur, &summary);
    publish(&summary);
}

static void monitor_task(void *arg)
{
    monitor_t *m = arg;
    int cur = 0;
    collect(m, &m->snap[cur]);  // so a base da primeira janela

    // A unica notificacao enviada a esta task e o pedido de parada.
    while (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(m->config.period_ms)) == 0) {
        const int prev = cur;
        cur ^= 1;
        run_window(m, &m->snap[prev], &m->snap[cur]);
    }

    xSemaphoreGive(s_done);  // a partir daqui stop() pode liberar m
    vTaskDelete(NULL);
}

static void monitor_free(monitor_t *m)
{
    free(m->snap[0].samples);
    free(m->snap[1].samples);
    free(m->status);
    free(m);
}

esp_err_t sys_monitor_start(const sys_monitor_config_t *config)
{
    ESP_RETURN_ON_FALSE(config, ESP_ERR_INVALID_ARG, TAG, "config nula");
    ESP_RETURN_ON_FALSE(config->period_ms >= PERIOD_MIN_MS && config->period_ms <= PERIOD_MAX_MS,
                        ESP_ERR_INVALID_ARG, TAG, "periodo fora da faixa");
    ESP_RETURN_ON_FALSE(config->max_tasks > 0 && config->task_stack >= STACK_MIN_BYTES &&
                        config->task_priority > tskIDLE_PRIORITY && config->task_priority < configMAX_PRIORITIES,
                        ESP_ERR_INVALID_ARG, TAG, "parametros da task invalidos");
    ESP_RETURN_ON_FALSE(s_monitor == NULL, ESP_ERR_INVALID_STATE, TAG, "monitor ja ativo");

    if (s_lock == NULL) {
        s_done = xSemaphoreCreateBinaryStatic(&s_done_buf);
        s_lock = xSemaphoreCreateMutexStatic(&s_lock_buf);
    }

    monitor_t *m = calloc(1, sizeof(*m));
    ESP_RETURN_ON_FALSE(m, ESP_ERR_NO_MEM, TAG, "sem memoria para o monitor");
    m->config = *config;
    m->status = calloc(config->max_tasks, sizeof(*m->status));
    m->snap[0].samples = calloc(config->max_tasks, sizeof(sys_monitor_sample_t));
    m->snap[1].samples = calloc(config->max_tasks, sizeof(sys_monitor_sample_t));
    if (!m->status || !m->snap[0].samples || !m->snap[1].samples ||
        xTaskCreatePinnedToCore(monitor_task, "sys_monitor", config->task_stack, m, config->task_priority,
                                &m->task, tskNO_AFFINITY) != pdPASS) {
        monitor_free(m);
        ESP_LOGE(TAG, "sem memoria para o monitor");
        return ESP_ERR_NO_MEM;
    }
    s_monitor = m;
    return ESP_OK;
}

esp_err_t sys_monitor_stop(void)
{
    monitor_t *m = s_monitor;
    ESP_RETURN_ON_FALSE(m, ESP_ERR_INVALID_STATE, TAG, "monitor nao esta ativo");

    xTaskNotifyGive(m->task);
    xSemaphoreTake(s_done, portMAX_DELAY);
    publish(NULL);
    monitor_free(m);
    s_monitor = NULL;
    return ESP_OK;
}

esp_err_t sys_monitor_get_summary(sys_monitor_summary_t *ret_summary)
{
    ESP_RETURN_ON_FALSE(ret_summary, ESP_ERR_INVALID_ARG, TAG, "argumento nulo");
    if (s_lock == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool valid = s_summary_valid;
    if (valid) {
        *ret_summary = s_summary;
    }
    xSemaphoreGive(s_lock);
    return valid ? ESP_OK : ESP_ERR_INVALID_STATE;
}
