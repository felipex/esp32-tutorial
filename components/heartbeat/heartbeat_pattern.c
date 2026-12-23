#include "heartbeat_pattern.h"

#include <stddef.h>

esp_err_t heartbeat_config_validate(const heartbeat_config_t *config)
{
    if (config == NULL || config->period_ms == 0 || config->pulse_ms == 0 || config->pulses == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    // 64 bits para que valores grandes nao estourem antes da comparacao.
    const uint64_t active_ms = 2ULL * config->pulse_ms * config->pulses;
    return (active_ms <= config->period_ms) ? ESP_OK : ESP_ERR_INVALID_ARG;
}

bool heartbeat_pattern_eval(const heartbeat_config_t *config, uint32_t elapsed_ms,
                            uint32_t *ret_ms_to_next)
{
    const uint32_t period = config->period_ms;
    const uint32_t pulse = config->pulse_ms;
    const uint32_t slot = 2U * pulse;
    const uint32_t active = config->pulses * slot;
    const uint32_t t = elapsed_ms % period;

    bool on = false;
    uint32_t next;

    if (t < active) {
        const uint32_t phase = t % slot;
        on = phase < pulse;
        if (on) {
            next = pulse - phase;
        } else {
            const uint32_t next_pulse = t - phase + slot;
            next = (next_pulse < active) ? next_pulse - t : period - t;
        }
    } else {
        next = period - t;
    }

    if (ret_ms_to_next != NULL) {
        *ret_ms_to_next = next;
    }
    return on;
}
