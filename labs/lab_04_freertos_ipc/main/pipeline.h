#pragma once

#include <stdint.h>

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/ringbuf.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define EVT_START   BIT0  ///< todos os objetos e tasks foram criados
#define EVT_LINK_UP BIT1  ///< enlace simulado ativo

/** Amostra trafegada, por copia, na fila. */
typedef struct {
    uint32_t seq;
    int64_t t_us;
    int32_t value;
} sample_t;

/** Contadores desde a partida, protegidos pelo mutex. */
typedef struct {
    uint32_t samples;
    uint32_t samples_dropped;
    uint32_t frames;
    uint32_t frames_dropped;
    uint32_t frames_sent;
} lab_stats_t;

typedef enum {
    TASK_SENSOR,
    TASK_PROCESSA,
    TASK_RELATORIO,
    TASK_NET_TX,
    TASK_LINK_SIM,
    TASK_COUNT,
} lab_task_id_t;

/** Handles do pipeline; somente leitura depois de EVT_START. */
typedef struct {
    QueueHandle_t samples;
    RingbufHandle_t frames;
    SemaphoreHandle_t tx_tokens;
    SemaphoreHandle_t stats_mutex;
    EventGroupHandle_t events;
    TaskHandle_t tasks[TASK_COUNT];
} pipeline_t;

/**
 * @brief Cria os objetos de IPC e as tasks e da a largada.
 *
 * Em falha, libera tudo o que ja tinha sido criado. Deve ser chamada uma vez.
 *
 * @return ESP_OK ou ESP_ERR_NO_MEM.
 */
esp_err_t pipeline_start(void);

/** @brief Bloqueia a task chamadora ate a largada. */
void pipeline_wait_start(const pipeline_t *p);

/** @brief Soma os campos de delta aos contadores globais. */
void pipeline_stats_add(const pipeline_t *p, const lab_stats_t *delta);

/** @brief Copia os contadores, para uso fora da secao protegida. */
void pipeline_stats_get(const pipeline_t *p, lab_stats_t *out);

// Tasks: recebem um const pipeline_t * como argumento.
void sensor_task(void *arg);
void processa_task(void *arg);
void relatorio_task(void *arg);
void net_tx_task(void *arg);
void link_sim_task(void *arg);
