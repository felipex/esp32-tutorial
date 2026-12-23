#include "cronometro.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_intr_alloc.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "autoteste.h"
#include "board_config.h"
#include "estatistica.h"
#include "pareamento.h"

static const char *TAG = "CRONOMETRO";

typedef struct {
    int64_t instante_us;
    borda_t borda;
} evento_t;

static QueueHandle_t s_fila;
static atomic_uint_least32_t s_perdidas;

static void IRAM_ATTR isr_borda(void *arg)
{
    // O instante vem primeiro: tudo o que vier antes dele vira erro de medida.
    const int64_t agora_us = esp_timer_get_time();
    evento_t evento;
    evento.instante_us = agora_us;
    evento.borda = (borda_t)(intptr_t)arg;

    BaseType_t acordou = pdFALSE;
    if (xQueueSendFromISR(s_fila, &evento, &acordou) != pdTRUE) {
        atomic_fetch_add(&s_perdidas, 1);
    }
    portYIELD_FROM_ISR(acordou);
}

static esp_err_t configurar_entrada(gpio_num_t gpio, borda_t borda)
{
    // GPIO34-39 (ESP32) nao tem pull-up interno.
    const bool tem_pullup = GPIO_IS_VALID_OUTPUT_GPIO(gpio);
    if (!tem_pullup) {
        ESP_LOGW(TAG, "GPIO%d sem pull-up interno: use resistor externo para 3V3", (int)gpio);
    }
#if CONFIG_CRONO_AUTOTESTE
    // Dreno aberto: o ESP32 so puxa para GND e nao briga com um botao ligado.
    const gpio_mode_t modo = GPIO_MODE_INPUT_OUTPUT_OD;
    ESP_RETURN_ON_ERROR(gpio_set_level(gpio, 1), TAG, "nivel inicial");
#else
    const gpio_mode_t modo = GPIO_MODE_INPUT;
#endif
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << gpio,
        .mode = modo,
        .pull_up_en = tem_pullup ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&config), TAG, "gpio_config");
    return gpio_isr_handler_add(gpio, isr_borda, (void *)(intptr_t)borda);
}

static void relatar_medida(const estatistica_t *e, int64_t duracao_us)
{
    double desvio;
    char texto[24] = "--";
    if (estatistica_desvio(e, &desvio)) {
        snprintf(texto, sizeof(texto), "%.2f", desvio);
    }
    ESP_LOGI(TAG, "Medida %lu: %lld us | media %.2f | desvio %s", (unsigned long)e->n,
             (long long)duracao_us, e->media, texto);
}

static void relatar_lote(const estatistica_t *e, const pareamento_t *p)
{
    double desvio = 0;
    (void)estatistica_desvio(e, &desvio);  // com lote de 1 medida, fica 0
    ESP_LOGI(TAG, "=== Lote: n=%lu | media %.2f us | desvio %.2f | min %lld | max %lld ===",
             (unsigned long)e->n, e->media, desvio, (long long)e->minimo, (long long)e->maximo);
#if CONFIG_CRONO_AUTOTESTE
    ESP_LOGI(TAG, "Autoteste: referencia %d us | erro medio %+.2f us", CONFIG_CRONO_AUTOTESTE_US,
             e->media - CONFIG_CRONO_AUTOTESTE_US);
#endif
    ESP_LOGI(TAG, "Ignoradas: repique=%lu fim_sem_inicio=%lu | expiradas=%lu descartadas=%lu | "
             "bordas perdidas=%lu",
             (unsigned long)p->repiques, (unsigned long)p->fins_sem_inicio,
             (unsigned long)p->expiradas, (unsigned long)p->descartadas,
             (unsigned long)atomic_load(&s_perdidas));
}

static void registrar_medida(estatistica_t *e, const pareamento_t *p, int64_t duracao_us)
{
    estatistica_adicionar(e, duracao_us);
    relatar_medida(e, duracao_us);
    if (CONFIG_CRONO_LOTE > 0 && e->n >= CONFIG_CRONO_LOTE) {
        relatar_lote(e, p);
        estatistica_iniciar(e);
    }
}

static TickType_t espera_ate_o_limite(const pareamento_t *p)
{
    const int64_t restante_us = pareamento_restante_us(p, esp_timer_get_time());
    if (restante_us < 0) {
        return portMAX_DELAY;
    }
    // +1 tick: acorda depois do limite, nunca pouco antes.
    return pdMS_TO_TICKS(restante_us / 1000) + 1;
}

static void task_cronometro(void *arg)
{
    // Inicializacao critica: sem interrupcoes nao ha cronometro.
    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_IRAM));
    ESP_ERROR_CHECK(configurar_entrada(INICIO_GPIO, BORDA_INICIO));
    ESP_ERROR_CHECK(configurar_entrada(FIM_GPIO, BORDA_FIM));
    ESP_ERROR_CHECK(autoteste_iniciar());
    ESP_LOGI(TAG, "Pronto no Core %d: inicio GPIO%d, fim GPIO%d", (int)xPortGetCoreID(),
             INICIO_GPIO, FIM_GPIO);

    const pareamento_config_t config = {
        .rearme_us = CONFIG_CRONO_REARME_MS * 1000LL,
        .limite_us = CONFIG_CRONO_LIMITE_S * 1000000LL,
    };
    pareamento_t pareamento;
    estatistica_t estatistica;
    pareamento_iniciar(&pareamento, &config);
    estatistica_iniciar(&estatistica);
    uint32_t perdidas_vistas = 0;

    while (true) {
        evento_t evento;
        const bool recebeu = xQueueReceive(s_fila, &evento, espera_ate_o_limite(&pareamento));

        const uint32_t perdidas = atomic_load(&s_perdidas);
        if (perdidas != perdidas_vistas) {
            // Falta uma borda em algum ponto da sequencia: as que ainda estao
            // na fila poderiam formar um par errado, entao tudo e descartado.
            ESP_LOGW(TAG, "Fila cheia: %lu borda(s) perdida(s), medida descartada",
                     (unsigned long)(perdidas - perdidas_vistas));
            perdidas_vistas = perdidas;
            xQueueReset(s_fila);
            pareamento_descartar(&pareamento);
            continue;
        }

        if (!recebeu) {
            // Uma borda pode ter chegado logo apos o timeout; ela decide.
            if (uxQueueMessagesWaiting(s_fila) == 0 &&
                pareamento_verificar_limite(&pareamento, esp_timer_get_time())) {
                ESP_LOGW(TAG, "Sem fim em %d s: medida cancelada", CONFIG_CRONO_LIMITE_S);
            }
            continue;
        }

        int64_t duracao_us = 0;
        switch (pareamento_borda(&pareamento, evento.borda, evento.instante_us, &duracao_us)) {
        case PAREAMENTO_CONCLUIDA:
            registrar_medida(&estatistica, &pareamento, duracao_us);
            break;
        case PAREAMENTO_EXPIRADA:
            ESP_LOGW(TAG, "Sem fim em %d s: medida cancelada", CONFIG_CRONO_LIMITE_S);
            break;
        case PAREAMENTO_INICIADA:
        case PAREAMENTO_IGNORADA:
            break;
        }
    }
}

esp_err_t cronometro_iniciar(void)
{
    s_fila = xQueueCreate(CRONO_FILA_TAMANHO, sizeof(evento_t));
    ESP_RETURN_ON_FALSE(s_fila != NULL, ESP_ERR_NO_MEM, TAG, "criar fila");

    if (xTaskCreatePinnedToCore(task_cronometro, "cronometro", CRONO_STACK, NULL,
                                CRONO_PRIORIDADE, NULL, CRONO_NUCLEO) != pdPASS) {
        vQueueDelete(s_fila);
        s_fila = NULL;
        ESP_LOGE(TAG, "Falha ao criar a task");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
