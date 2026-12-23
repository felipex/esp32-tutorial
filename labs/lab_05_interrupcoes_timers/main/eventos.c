#include "eventos.h"

#include <stdatomic.h>
#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_cpu.h"
#include "esp_intr_alloc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "board_config.h"
#include "led_driver.h"
#include "timers.h"

static const char *TAG = "EVENTOS";

typedef enum {
    EVENTO_BOTAO,
    EVENTO_AUTOTESTE,
    EVENTO_APAGAR_LED,
} evento_tipo_t;

typedef struct {
    evento_tipo_t tipo;
    uint32_t ciclos_borda;  // so no autoteste
    uint32_t ciclos_isr;    // so no autoteste
    int64_t instante_us;    // so no botao
} evento_t;

estatistica_t g_latencia_isr = ESTATISTICA_INICIAL;
estatistica_t g_latencia_task = ESTATISTICA_INICIAL;

static QueueHandle_t s_fila;
static TaskHandle_t s_task_gerador;
static esp_timer_handle_t s_timer_led;
static volatile uint32_t s_ciclos_borda;
static atomic_uint_least32_t s_perdidos;

static void IRAM_ATTR enviar_da_isr(const evento_t *evento)
{
    BaseType_t acordou = pdFALSE;
    if (xQueueSendFromISR(s_fila, evento, &acordou) != pdTRUE) {
        atomic_fetch_add(&s_perdidos, 1);
    }
    // Troca de contexto ja na saida da ISR, sem esperar o proximo tick.
    portYIELD_FROM_ISR(acordou);
}

static void IRAM_ATTR isr_botao(void *arg)
{
    evento_t evento;
    evento.tipo = EVENTO_BOTAO;
    evento.ciclos_borda = 0;
    evento.ciclos_isr = 0;
    evento.instante_us = esp_timer_get_time();
    enviar_da_isr(&evento);
}

static void IRAM_ATTR isr_autoteste(void *arg)
{
    const uint32_t agora = esp_cpu_get_cycle_count();
    evento_t evento;
    evento.tipo = EVENTO_AUTOTESTE;
    evento.ciclos_borda = s_ciclos_borda;
    evento.ciclos_isr = agora;
    evento.instante_us = 0;
    enviar_da_isr(&evento);
}

// Roda na task "esp_timer". O led_driver nao e thread-safe, entao o callback
// so pede a task dona do LED que o apague.
static void ao_fim_do_pulso(void *arg)
{
    const evento_t evento = { .tipo = EVENTO_APAGAR_LED };
    if (xQueueSend(s_fila, &evento, 0) != pdTRUE) {
        ESP_LOGW(TAG, "Fila cheia: LED nao sera apagado agora");
    }
}

static esp_err_t instalar_interrupcoes(void)
{
    // GPIO34-39 (ESP32) nao tem pull-up interno.
    const bool tem_pullup = GPIO_IS_VALID_OUTPUT_GPIO(BOTAO_GPIO);
    if (!tem_pullup) {
        ESP_LOGW(TAG, "GPIO%d sem pull-up interno: use resistor externo para 3V3", BOTAO_GPIO);
    }
    const gpio_config_t botao = {
        .pin_bit_mask = 1ULL << BOTAO_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = tem_pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    // Entrada e saida ao mesmo tempo: a borda gerada dispara a propria ISR.
    const gpio_config_t autoteste = {
        .pin_bit_mask = 1ULL << AUTOTESTE_GPIO,
        .mode = GPIO_MODE_INPUT_OUTPUT,
        .intr_type = GPIO_INTR_POSEDGE,
    };

    ESP_RETURN_ON_ERROR(gpio_set_level(AUTOTESTE_GPIO, 0), TAG, "nivel inicial");
    // ESP_INTR_FLAG_IRAM: as ISRs tambem rodam com a cache da flash desabilitada.
    ESP_RETURN_ON_ERROR(gpio_install_isr_service(ESP_INTR_FLAG_IRAM), TAG, "servico de ISR");
    ESP_RETURN_ON_ERROR(gpio_config(&botao), TAG, "GPIO do botao");
    ESP_RETURN_ON_ERROR(gpio_config(&autoteste), TAG, "GPIO do autoteste");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(BOTAO_GPIO, isr_botao, NULL), TAG, "ISR do botao");
    ESP_RETURN_ON_ERROR(gpio_isr_handler_add(AUTOTESTE_GPIO, isr_autoteste, NULL), TAG,
                        "ISR do autoteste");
    return ESP_OK;
}

static void acender_led(led_driver_handle_t led)
{
    esp_err_t err = led_driver_on(led);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Falha ao acender LED: %s", esp_err_to_name(err));
        return;
    }
    // ESP_ERR_INVALID_STATE so indica que o timer nao estava rodando.
    err = esp_timer_stop(s_timer_led);
    if (err == ESP_OK || err == ESP_ERR_INVALID_STATE) {
        err = esp_timer_start_once(s_timer_led, LED_PULSO_US);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Falha no timer do LED: %s", esp_err_to_name(err));
    }
}

static void task_eventos(void *arg)
{
    // Inicializacao critica: sem LED ou interrupcoes o lab nao tem o que mostrar.
    const led_driver_config_t led_cfg = LED_DRIVER_DEFAULT_CONFIG();
    led_driver_handle_t led = NULL;
    ESP_ERROR_CHECK(led_driver_new(&led_cfg, &led));
    ESP_ERROR_CHECK(instalar_interrupcoes());
    ESP_ERROR_CHECK(timers_iniciar_gptimer(s_task_gerador));
    ESP_LOGI(TAG, "ISRs de GPIO e GPTimer instaladas no Core %d", (int)xPortGetCoreID());

    int64_t ultimo_toque_us = 0;
    uint32_t toques = 0;
    uint32_t ignoradas = 0;

    while (true) {
        evento_t evento;
        if (xQueueReceive(s_fila, &evento, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        const uint32_t agora = esp_cpu_get_cycle_count();

        switch (evento.tipo) {
        case EVENTO_AUTOTESTE:
            // Subtracao sem sinal: correta mesmo se o contador der a volta.
            estatistica_adicionar(&g_latencia_isr, evento.ciclos_isr - evento.ciclos_borda);
            estatistica_adicionar(&g_latencia_task, agora - evento.ciclos_isr);
            break;
        case EVENTO_BOTAO:
            if (toques > 0 &&
                evento.instante_us - ultimo_toque_us < CONFIG_LAB05_BLOQUEIO_MS * 1000LL) {
                ignoradas++;
                break;
            }
            ultimo_toque_us = evento.instante_us;
            toques++;
            acender_led(led);
            ESP_LOGI(TAG, "Toque %lu em %lld us (bordas ignoradas: %lu)", (unsigned long)toques,
                     (long long)evento.instante_us, (unsigned long)ignoradas);
            break;
        case EVENTO_APAGAR_LED: {
            esp_err_t err = led_driver_off(led);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "Falha ao apagar LED: %s", esp_err_to_name(err));
            }
            break;
        }
        }
    }
}

static void task_gerador(void *arg)
{
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        s_ciclos_borda = esp_cpu_get_cycle_count();
        // GPIO validado na inicializacao: gpio_set_level nao falha aqui.
        (void)gpio_set_level(AUTOTESTE_GPIO, 1);
        (void)gpio_set_level(AUTOTESTE_GPIO, 0);
    }
}

esp_err_t eventos_iniciar(void)
{
    s_fila = xQueueCreate(FILA_TAMANHO, sizeof(evento_t));
    ESP_RETURN_ON_FALSE(s_fila != NULL, ESP_ERR_NO_MEM, TAG, "criar fila");

    esp_err_t ret = ESP_OK;
    const esp_timer_create_args_t timer_led = {
        .callback = ao_fim_do_pulso,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "apagar_led",
    };
    ESP_GOTO_ON_ERROR(esp_timer_create(&timer_led, &s_timer_led), falha, TAG, "timer do LED");

    // O gerador vem antes: a task de eventos passa o handle dele ao GPTimer.
    ESP_GOTO_ON_FALSE(xTaskCreatePinnedToCore(task_gerador, "gerador", GERADOR_STACK, NULL,
                                              GERADOR_PRIORIDADE, &s_task_gerador,
                                              APP_NUCLEO) == pdPASS,
                      ESP_ERR_NO_MEM, falha, TAG, "criar task gerador");
    ESP_GOTO_ON_FALSE(xTaskCreatePinnedToCore(task_eventos, "eventos", EVENTOS_STACK, NULL,
                                              EVENTOS_PRIORIDADE, NULL, APP_NUCLEO) == pdPASS,
                      ESP_ERR_NO_MEM, falha, TAG, "criar task eventos");
    return ESP_OK;

falha:
    if (s_task_gerador != NULL) {
        vTaskDelete(s_task_gerador);
        s_task_gerador = NULL;
    }
    if (s_timer_led != NULL) {
        esp_timer_delete(s_timer_led);
        s_timer_led = NULL;
    }
    vQueueDelete(s_fila);
    s_fila = NULL;
    return ret;
}

uint32_t eventos_perdidos(void)
{
    return atomic_load(&s_perdidos);
}
