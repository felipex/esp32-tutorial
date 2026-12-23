#include "autoteste.h"

#include "sdkconfig.h"

#if CONFIG_CRONO_AUTOTESTE

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_check.h"

#include "board_config.h"

static const char *TAG = "AUTOTESTE";

#define FASES_POR_CICLO (AUTOTESTE_CICLO_US / CONFIG_CRONO_AUTOTESTE_US)
_Static_assert(FASES_POR_CICLO > 3, "ciclo curto demais para o intervalo de referencia");

// A distancia entre as fases 0 e 1 e um periodo do alarme: e a referencia.
static bool IRAM_ATTR ao_alarme(gptimer_handle_t timer, const gptimer_alarm_event_data_t *edata,
                                void *ctx)
{
    static uint32_t fase;

    if (fase == 0) {
        gpio_set_level(INICIO_GPIO, 0);
    } else if (fase == 1) {
        gpio_set_level(FIM_GPIO, 0);
    } else if (fase == 2) {
        gpio_set_level(INICIO_GPIO, 1);
        gpio_set_level(FIM_GPIO, 1);
    }
    if (++fase >= FASES_POR_CICLO) {
        fase = 0;
    }
    return false;
}

esp_err_t autoteste_iniciar(void)
{
    const gptimer_config_t config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = AUTOTESTE_RESOLUCAO_HZ,
    };
    gptimer_handle_t timer = NULL;
    ESP_RETURN_ON_ERROR(gptimer_new_timer(&config, &timer), TAG, "gptimer_new_timer");

    esp_err_t ret = ESP_OK;
    bool habilitado = false;
    const gptimer_event_callbacks_t callbacks = { .on_alarm = ao_alarme };
    const gptimer_alarm_config_t alarme = {
        .alarm_count = CONFIG_CRONO_AUTOTESTE_US,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_GOTO_ON_ERROR(gptimer_register_event_callbacks(timer, &callbacks, NULL), falha, TAG,
                      "registrar callback");
    ESP_GOTO_ON_ERROR(gptimer_set_alarm_action(timer, &alarme), falha, TAG, "configurar alarme");
    ESP_GOTO_ON_ERROR(gptimer_enable(timer), falha, TAG, "gptimer_enable");
    habilitado = true;
    ESP_GOTO_ON_ERROR(gptimer_start(timer), falha, TAG, "gptimer_start");
    ESP_LOGW(TAG, "Autoteste ativo: bordas geradas a cada %d us de referencia",
             CONFIG_CRONO_AUTOTESTE_US);
    return ESP_OK;

falha:
    if (habilitado) {
        gptimer_disable(timer);
    }
    gptimer_del_timer(timer);
    return ret;
}

#else

esp_err_t autoteste_iniciar(void)
{
    return ESP_OK;
}

#endif
