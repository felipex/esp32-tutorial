#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "sdkconfig.h"
#include "sys_monitor_calc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SYS_MONITOR_MAX_CORES 2

typedef struct {
    uint32_t period_ms;         ///< intervalo entre relatorios (1000 a 3600000)
    uint32_t max_tasks;         ///< capacidade dos buffers
    uint32_t task_priority;
    uint32_t task_stack;        ///< bytes
    uint32_t stack_warn_bytes;  ///< 0 desliga o aviso
    uint32_t heap_warn_bytes;   ///< 0 desliga o aviso
} sys_monitor_config_t;

/** Configuracao padrao vinda do Kconfig (menu "System Monitor"). */
#define SYS_MONITOR_DEFAULT_CONFIG() {                        \
    .period_ms = CONFIG_SYS_MONITOR_PERIOD_MS,                \
    .max_tasks = CONFIG_SYS_MONITOR_MAX_TASKS,                \
    .task_priority = CONFIG_SYS_MONITOR_TASK_PRIORITY,        \
    .task_stack = CONFIG_SYS_MONITOR_TASK_STACK,              \
    .stack_warn_bytes = CONFIG_SYS_MONITOR_STACK_WARN_BYTES,  \
    .heap_warn_bytes = CONFIG_SYS_MONITOR_HEAP_WARN_BYTES,    \
}

/** Resumo da ultima janela. Heap: memoria interna acessivel por byte. */
typedef struct {
    uint32_t window_ms;           ///< duracao medida da janela
    uint32_t heap_free;
    uint32_t heap_min_free;       ///< minimo desde o boot
    uint32_t heap_largest_block;
    /** false se havia mais tasks que max_tasks: os campos abaixo nao valem. */
    bool tasks_valid;
    uint32_t collect_us;          ///< duracao da coleta das tasks
    uint32_t task_count;
    uint32_t core_load_permille[SYS_MONITOR_MAX_CORES]; ///< ou SYS_MONITOR_CPU_UNKNOWN
    uint32_t min_stack_free;      ///< menor folga entre todas as tasks (bytes)
    char min_stack_task[SYS_MONITOR_NAME_LEN];
} sys_monitor_summary_t;

/**
 * @brief Aloca os buffers e cria a task do monitor (instancia unica).
 *
 * start() e stop() devem ser chamadas por uma unica task de controle.
 *
 * @return ESP_OK, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE (ja ativo) ou
 *         ESP_ERR_NO_MEM.
 */
esp_err_t sys_monitor_start(const sys_monitor_config_t *config);

/**
 * @brief Encerra a task e libera os buffers. Bloqueia ate a task sair.
 *
 * @return ESP_OK ou ESP_ERR_INVALID_STATE (nao esta ativo).
 */
esp_err_t sys_monitor_stop(void);

/**
 * @brief Copia o ultimo resumo. Pode ser chamada por qualquer task, nao por ISR.
 *
 * @return ESP_OK, ESP_ERR_INVALID_ARG ou ESP_ERR_INVALID_STATE (antes da
 *         primeira janela completa ou com o monitor parado).
 */
esp_err_t sys_monitor_get_summary(sys_monitor_summary_t *ret_summary);

#ifdef __cplusplus
}
#endif
