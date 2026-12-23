#include "sys_monitor_calc.h"

static uint32_t to_permille(uint64_t delta_us, uint64_t window_us)
{
    const uint64_t permille = (delta_us * 1000U + window_us / 2U) / window_us;
    return (permille < SYS_MONITOR_CPU_UNKNOWN) ? (uint32_t)permille : SYS_MONITOR_CPU_UNKNOWN - 1U;
}

void sys_monitor_calc_compare(sys_monitor_sample_t *prev, size_t prev_count,
                              sys_monitor_sample_t *cur, size_t cur_count, uint64_t window_us)
{
    for (size_t p = 0; p < prev_count; p++) {
        prev[p].ended = true;
    }

    for (size_t c = 0; c < cur_count; c++) {
        cur[c].is_new = true;
        cur[c].cpu_permille = SYS_MONITOR_CPU_UNKNOWN;

        for (size_t p = 0; p < prev_count; p++) {
            if (prev[p].id != cur[c].id) {
                continue;
            }
            prev[p].ended = false;
            cur[c].is_new = false;
            cur[c].stack_warned = prev[p].stack_warned;
            if (window_us > 0 && cur[c].runtime_us >= prev[p].runtime_us) {
                cur[c].cpu_permille = to_permille(cur[c].runtime_us - prev[p].runtime_us, window_us);
            }
            break;
        }
    }
}

uint32_t sys_monitor_calc_core_load(const sys_monitor_sample_t *samples, size_t count, int core)
{
    for (size_t i = 0; i < count; i++) {
        if (core >= 0 && samples[i].idle_core == core) {
            const uint32_t idle = samples[i].cpu_permille;
            if (idle == SYS_MONITOR_CPU_UNKNOWN) {
                return SYS_MONITOR_CPU_UNKNOWN;
            }
            return (idle < 1000U) ? 1000U - idle : 0U;
        }
    }
    return SYS_MONITOR_CPU_UNKNOWN;
}
