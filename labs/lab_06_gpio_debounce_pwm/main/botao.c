#include "botao.h"

#include <stdatomic.h>
#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_intr_alloc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"

static const char *TAG = "BOTAO";

static TaskHandle_t s_task;
static botao_callback_t s_ao_evento;
static atomic_uint_least32_t s_bordas;
static atomic_uint_least32_t s_pressionados;
static atomic_uint_least32_t s_soltos;
static atomic_uint_least32_t s_cliques;
static atomic_uint_least32_t s_longos;

// A ISR so avisa. O nivel e lido pela task, depois que os repiques acabam.
static void IRAM_ATTR isr_botao(void *arg)
{
    BaseType_t acordou = pdFALSE;
    atomic_fetch_add(&s_bordas, 1);
    vTaskNotifyGiveFromISR(s_task, &acordou);
    portYIELD_FROM_ISR(acordou);
}

static bool pressionado(void)
{
    return gpio_get_level(BOTAO_GPIO) == 0;
}

static esp_err_t configurar_gpio(void)
{
    // GPIO34-39 (ESP32) nao tem pull-up interno.
    const bool tem_pullup = GPIO_IS_VALID_OUTPUT_GPIO(BOTAO_GPIO);
    if (!tem_pullup) {
        ESP_LOGW(TAG, "GPIO%d sem pull-up interno: use resistor externo para 3V3", BOTAO_GPIO);
    }
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << BOTAO_GPIO,
#if CONFIG_LAB06_AUTOTESTE
        .mode = GPIO_MODE_INPUT_OUTPUT,
#else
        .mode = GPIO_MODE_INPUT,
#endif
        .pull_up_en = tem_pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_ANYEDGE,
    };
#if CONFIG_LAB06_AUTOTESTE
    ESP_RETURN_ON_ERROR(gpio_set_level(BOTAO_GPIO, 1), TAG, "nivel inicial");
#endif
    ESP_RETURN_ON_ERROR(gpio_install_isr_service(ESP_INTR_FLAG_IRAM), TAG, "servico de ISR");
    ESP_RETURN_ON_ERROR(gpio_config(&config), TAG, "GPIO do botao");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(BOTAO_GPIO, isr_botao, NULL), TAG, "ISR do botao");
    return ESP_OK;
}

static void publicar(uint32_t eventos)
{
    if (eventos & BOTAO_PRESSIONADO) {
        atomic_fetch_add(&s_pressionados, 1);
    }
    if (eventos & BOTAO_SOLTO) {
        atomic_fetch_add(&s_soltos, 1);
    }
    if (eventos & BOTAO_CLIQUE) {
        atomic_fetch_add(&s_cliques, 1);
    }
    if (eventos & BOTAO_LONGO) {
        atomic_fetch_add(&s_longos, 1);
    }
    s_ao_evento(eventos);
}

// Espera a proxima amostra e devolve quantas bordas chegaram desde a anterior.
static uint32_t esperar(const botao_logica_t *logica)
{
    if (botao_logica_instavel(logica)) {
        vTaskDelay(pdMS_TO_TICKS(BOTAO_AMOSTRA_MS));
        return ulTaskNotifyTake(pdTRUE, 0);
    }

    const int64_t prazo = botao_logica_prazo(logica);
    if (prazo == BOTAO_SEM_PRAZO) {
        return ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
    const int64_t falta_us = prazo - esp_timer_get_time();
    // +1 tick: a divisao arredonda para baixo e a task acordaria antes do prazo.
    const TickType_t ticks = falta_us > 0 ? pdMS_TO_TICKS(falta_us / 1000) + 1 : 0;
    return ulTaskNotifyTake(pdTRUE, ticks);
}

static void task_botao(void *arg)
{
    ESP_ERROR_CHECK(configurar_gpio());
    ESP_LOGI(TAG, "GPIO%d, debounce de %d ms, toque longo de %d ms, ISR no Core %d", BOTAO_GPIO,
             CONFIG_LAB06_DEBOUNCE_MS, CONFIG_LAB06_LONGO_MS, (int)xPortGetCoreID());

    const botao_config_t config = {
        .debounce_us = CONFIG_LAB06_DEBOUNCE_MS * 1000LL,
        .longo_us = CONFIG_LAB06_LONGO_MS * 1000LL,
    };
    botao_logica_t logica;
    botao_logica_iniciar(&logica, &config, pressionado(), esp_timer_get_time());

    while (true) {
        const uint32_t bordas = esperar(&logica);
        const uint32_t eventos =
            botao_logica_amostrar(&logica, pressionado(), bordas > 0, esp_timer_get_time());
        if (eventos != 0) {
            publicar(eventos);
        }
    }
}

esp_err_t botao_iniciar(botao_callback_t ao_evento)
{
    ESP_RETURN_ON_FALSE(ao_evento != NULL, ESP_ERR_INVALID_ARG, TAG, "callback ausente");
    s_ao_evento = ao_evento;
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(task_botao, "botao", BOTAO_STACK, NULL,
                                                BOTAO_PRIORIDADE, &s_task, APP_NUCLEO) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "criar task botao");
    return ESP_OK;
}

botao_contadores_t botao_contadores(void)
{
    return (botao_contadores_t) {
        .bordas = atomic_load(&s_bordas),
        .pressionados = atomic_load(&s_pressionados),
        .soltos = atomic_load(&s_soltos),
        .cliques = atomic_load(&s_cliques),
        .longos = atomic_load(&s_longos),
    };
}
