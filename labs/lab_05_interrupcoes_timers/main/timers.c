#include "timers.h"

#include <stdbool.h>

#include "driver/gptimer.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

#include "board_config.h"

static const char *TAG = "TIMERS";

estatistica_t g_intervalo_gptimer = ESTATISTICA_INICIAL;
estatistica_t g_intervalo_esp_timer = ESTATISTICA_INICIAL;

static TaskHandle_t s_task_autoteste;

// Contexto de ISR: precisa ficar em IRAM e so tocar em dados em DRAM
// (CONFIG_GPTIMER_ISR_CACHE_SAFE=y).
static bool IRAM_ATTR ao_alarme_gptimer(gptimer_handle_t timer,
                                        const gptimer_alarm_event_data_t *edata, void *ctx)
{
    static int64_t anterior_us;
    static uint32_t alarmes;

    const int64_t agora_us = esp_timer_get_time();
    if (anterior_us != 0) {
        estatistica_adicionar(&g_intervalo_gptimer, (uint32_t)(agora_us - anterior_us));
    }
    anterior_us = agora_us;

    BaseType_t acordou = pdFALSE;
    if (++alarmes >= ALARMES_POR_AUTOTESTE) {
        alarmes = 0;
        vTaskNotifyGiveFromISR(s_task_autoteste, &acordou);
    }
    // O driver faz o portYIELD_FROM_ISR() quando o retorno e true.
    return acordou == pdTRUE;
}

// Contexto de task (task "esp_timer"), nao de ISR.
static void ao_periodo_esp_timer(void *arg)
{
    static int64_t anterior_us;

    const int64_t agora_us = esp_timer_get_time();
    if (anterior_us != 0) {
        estatistica_adicionar(&g_intervalo_esp_timer, (uint32_t)(agora_us - anterior_us));
    }
    anterior_us = agora_us;
}

#if CONFIG_LAB05_CARGA_ESP_TIMER
// Contraexemplo proposital: enquanto espera, nenhum outro callback de
// esp_timer e executado.
static void carga_simulada(void *arg)
{
    esp_rom_delay_us(CARGA_DURACAO_US);
}
#endif

esp_err_t timers_iniciar_gptimer(TaskHandle_t task_autoteste)
{
    ESP_RETURN_ON_FALSE(task_autoteste != NULL, ESP_ERR_INVALID_ARG, TAG, "task nula");
    s_task_autoteste = task_autoteste;

    const gptimer_config_t config = {
        .clk_src = GPTIMER_CLK_SRC_DEFAULT,
        .direction = GPTIMER_COUNT_UP,
        .resolution_hz = GPTIMER_RESOLUCAO_HZ,
    };
    gptimer_handle_t timer = NULL;
    ESP_RETURN_ON_ERROR(gptimer_new_timer(&config, &timer), TAG, "gptimer_new_timer");

    esp_err_t ret = ESP_OK;
    bool habilitado = false;
    const gptimer_event_callbacks_t callbacks = { .on_alarm = ao_alarme_gptimer };
    ESP_GOTO_ON_ERROR(gptimer_register_event_callbacks(timer, &callbacks, NULL), falha, TAG,
                      "registrar callback");

    const gptimer_alarm_config_t alarme = {
        .alarm_count = TIMER_PERIODO_US,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    ESP_GOTO_ON_ERROR(gptimer_set_alarm_action(timer, &alarme), falha, TAG, "configurar alarme");
    ESP_GOTO_ON_ERROR(gptimer_enable(timer), falha, TAG, "gptimer_enable");
    habilitado = true;
    ESP_GOTO_ON_ERROR(gptimer_start(timer), falha, TAG, "gptimer_start");
    return ESP_OK;

falha:
    if (habilitado) {
        gptimer_disable(timer);
    }
    gptimer_del_timer(timer);
    return ret;
}

static esp_err_t criar_periodico(const char *nome, esp_timer_cb_t callback, uint64_t periodo_us)
{
    const esp_timer_create_args_t args = {
        .callback = callback,
        .dispatch_method = ESP_TIMER_TASK,
        .name = nome,
    };
    esp_timer_handle_t timer = NULL;
    ESP_RETURN_ON_ERROR(esp_timer_create(&args, &timer), TAG, "criar %s", nome);

    esp_err_t err = esp_timer_start_periodic(timer, periodo_us);
    if (err != ESP_OK) {
        esp_timer_delete(timer);
        ESP_LOGE(TAG, "Falha ao iniciar %s: %s", nome, esp_err_to_name(err));
    }
    return err;
}

esp_err_t timers_iniciar_esp_timer(void)
{
    ESP_RETURN_ON_ERROR(criar_periodico("medicao", ao_periodo_esp_timer, TIMER_PERIODO_US), TAG,
                        "timer de medicao");
#if CONFIG_LAB05_CARGA_ESP_TIMER
    ESP_RETURN_ON_ERROR(criar_periodico("carga", carga_simulada, CARGA_PERIODO_US), TAG,
                        "timer de carga");
    ESP_LOGW(TAG, "Carga simulada ativa: callback de %d us a cada %d us", CARGA_DURACAO_US,
             CARGA_PERIODO_US);
#endif
    return ESP_OK;
}
