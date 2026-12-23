#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SYS_MONITOR_NAME_LEN 16

/** Uso de CPU indisponivel (task nova, janela nula ou estatisticas desligadas). */
#define SYS_MONITOR_CPU_UNKNOWN UINT32_MAX

/** Dados de uma task numa coleta. */
typedef struct {
    uint64_t runtime_us;              ///< contador acumulado desde a criacao da task
    uint32_t id;                      ///< numero unico; o handle pode ser reutilizado
    uint32_t stack_free;              ///< menor folga de stack ja registrada (bytes)
    uint32_t cpu_permille;            ///< resultado: 1000 = um nucleo inteiro
    char name[SYS_MONITOR_NAME_LEN];
    uint8_t priority;
    int8_t core;                      ///< -1: sem nucleo fixo ou desconhecido
    int8_t idle_core;                 ///< nucleo do qual esta e a task IDLE; -1: nao e IDLE
    bool is_new;                      ///< resultado: ausente na coleta anterior
    bool ended;                       ///< resultado (coleta anterior): ausente na atual
    bool stack_warned;                ///< aviso ja emitido; herdado da coleta anterior
} sys_monitor_sample_t;

/**
 * @brief Compara duas coletas e preenche os campos de resultado (funcao pura).
 *
 * O uso pode passar de 1000: o FreeRTOS so atualiza o contador quando a task
 * sai da CPU, entao parte de uma janela pode ser contabilizada na seguinte.
 *
 * @param window_us  duracao da janela; 0 deixa todo o uso como desconhecido
 */
void sys_monitor_calc_compare(sys_monitor_sample_t *prev, size_t prev_count,
                              sys_monitor_sample_t *cur, size_t cur_count, uint64_t window_us);

/**
 * @brief Carga de um nucleo, em permille: o que a task IDLE dele nao usou.
 *
 * @return 0 a 1000, ou SYS_MONITOR_CPU_UNKNOWN sem dados da IDLE.
 */
uint32_t sys_monitor_calc_core_load(const sys_monitor_sample_t *samples, size_t count, int core);

#ifdef __cplusplus
}
#endif
