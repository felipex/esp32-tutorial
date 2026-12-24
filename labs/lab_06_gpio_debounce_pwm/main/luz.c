#include "luz.h"

#include <stdbool.h>
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "board_config.h"
#include "curva_brilho.h"

static const char *TAG = "LUZ";

#define PWM_MODO                LEDC_LOW_SPEED_MODE
#define SEGMENTO_US             (SEGMENTO_MS * 1000LL)
#define FADE_US                 (CONFIG_LAB06_FADE_MS * 1000LL)
#define RESPIRAR_US             (CONFIG_LAB06_RESPIRAR_MS * 1000LL)

static const uint32_t NIVEIS[] = { 0, 250, 500, BRILHO_MAX };
#define NUM_NIVEIS (sizeof(NIVEIS) / sizeof(NIVEIS[0]))

typedef enum {
    MODO_FIXO,
    MODO_TRANSICAO,
    MODO_RESPIRANDO,
} modo_t;

typedef struct {
    luz_comando_t comando;
    int64_t enviado_us;
} mensagem_t;

typedef struct {
    modo_t modo;
    size_t nivel;     // indice em NIVEIS
    uint32_t brilho;  // destino do ultimo segmento
    uint32_t duty;    // idem, em contagens do LEDC
    uint32_t origem;  // brilho no inicio da transicao
    int64_t inicio_us;
} luz_t;

static QueueHandle_t s_fila;
static TaskHandle_t s_task;

// Roda na ISR do LEDC. O driver exige que fique em IRAM.
static bool IRAM_ATTR ao_fim_do_fade(const ledc_cb_param_t *param, void *arg)
{
    BaseType_t acordou = pdFALSE;
    if (param->event == LEDC_FADE_END_EVT) {
        vTaskNotifyGiveFromISR(s_task, &acordou);
    }
    return acordou == pdTRUE;
}

static esp_err_t configurar_canal(uint32_t duty)
{
    const ledc_channel_config_t canal = {
        .gpio_num = LED_GPIO,
        .speed_mode = PWM_MODO,
        .channel = PWM_CANAL,
        .timer_sel = PWM_TIMER,
        .duty = duty,
#if !CONFIG_LAB06_LED_ATIVO_ALTO
        .flags.output_invert = 1,
#endif
    };
    ledc_cbs_t callbacks = { .fade_cb = ao_fim_do_fade };
    ESP_RETURN_ON_ERROR(ledc_channel_config(&canal), TAG, "canal do LEDC");
    ESP_RETURN_ON_ERROR(ledc_fade_func_install(0), TAG, "servico de fade");
    ESP_RETURN_ON_ERROR(ledc_cb_register(PWM_MODO, PWM_CANAL, &callbacks, NULL), TAG,
                        "callback de fade");
    return ESP_OK;
}

static esp_err_t configurar_pwm(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = PWM_MODO,
        .duty_resolution = PWM_BITS,
        .timer_num = PWM_TIMER,
        .freq_hz = PWM_FREQ_HZ,
        .clk_cfg = LEDC_USE_APB_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "timer do LEDC");
    return configurar_canal(0);
}

// Sem o aviso de fim, o driver considera o fade em curso e a proxima chamada
// bloquearia para sempre. Reinstalar o servico descarta esse estado.
static void recuperar(luz_t *luz)
{
    ESP_LOGE(TAG, "Fade sem aviso de fim em %d ms: reiniciando o canal", SEGMENTO_LIMITE_MS);
    ledc_fade_func_uninstall();
    const esp_err_t err = configurar_canal(luz->duty);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao reiniciar o canal: %s", esp_err_to_name(err));
    }
}

// Leva o LED ate o brilho em um segmento, sem chamar o LEDC enquanto ele roda.
static void executar_segmento(luz_t *luz, uint32_t brilho, int64_t duracao_us)
{
    const uint32_t ciclos = (uint32_t)(duracao_us * PWM_FREQ_HZ / 1000000);
    const uint32_t duty = curva_duty(brilho, PWM_DUTY_MAX);
    const uint32_t delta = duty > luz->duty ? duty - luz->duty : luz->duty - duty;
    luz->brilho = brilho;
    if (delta == 0) {
        // Perto do zero a curva e quase plana: nao ha o que mudar neste segmento.
        vTaskDelay(pdMS_TO_TICKS(duracao_us / 1000));
        return;
    }

    const curva_fade_t fade = curva_fade(delta, ciclos > 0 ? ciclos : 1);
    ulTaskNotifyTake(pdTRUE, 0);
    esp_err_t err = ledc_set_fade_with_step(PWM_MODO, PWM_CANAL, duty, fade.escala, fade.ciclos);
    if (err == ESP_OK) {
        err = ledc_fade_start(PWM_MODO, PWM_CANAL, LEDC_FADE_NO_WAIT);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha no fade: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(SEGMENTO_MS));
        return;
    }
    luz->duty = duty;
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SEGMENTO_LIMITE_MS)) == 0) {
        recuperar(luz);
    }
}

static void iniciar_transicao(luz_t *luz)
{
    luz->modo = MODO_TRANSICAO;
    luz->origem = luz->brilho;
    luz->inicio_us = esp_timer_get_time();
}

static void iniciar_respiracao(luz_t *luz)
{
    luz->modo = MODO_RESPIRANDO;
    // Entra no ciclo pelo brilho atual, para o LED nao dar um salto.
    luz->inicio_us = esp_timer_get_time() - curva_respirar_inicio(luz->brilho, RESPIRAR_US);
}

static void tratar_comando(luz_t *luz, const mensagem_t *msg)
{
    const int espera_ms = (int)((esp_timer_get_time() - msg->enviado_us) / 1000);
    const bool respirando = luz->modo == MODO_RESPIRANDO;

    if (msg->comando == LUZ_RESPIRAR && !respirando) {
        iniciar_respiracao(luz);
        ESP_LOGI(TAG, "Respirando (comando atendido em %d ms)", espera_ms);
        return;
    }
    if (msg->comando == LUZ_AVANCAR && !respirando) {
        luz->nivel = (luz->nivel + 1) % NUM_NIVEIS;
    }
    iniciar_transicao(luz);
    ESP_LOGI(TAG, "Brilho -> %lu%% (comando atendido em %d ms)",
             (unsigned long)(NIVEIS[luz->nivel] * 100 / BRILHO_MAX), espera_ms);
}

static void avancar_efeito(luz_t *luz)
{
    // O alvo vem do relogio, e nao de uma contagem de segmentos: assim o
    // arredondamento de cada fade nao se acumula na duracao total.
    const int64_t decorrido_us = esp_timer_get_time() - luz->inicio_us;

    if (luz->modo == MODO_RESPIRANDO) {
        executar_segmento(luz, curva_respirar(decorrido_us + SEGMENTO_US, RESPIRAR_US),
                          SEGMENTO_US);
        return;
    }

    const uint32_t destino = NIVEIS[luz->nivel];
    int64_t duracao_us = FADE_US - decorrido_us;
    if (duracao_us > SEGMENTO_US) {
        duracao_us = SEGMENTO_US;
    } else if (duracao_us < 0) {
        duracao_us = 0;
    }
    const int64_t alvo_us = decorrido_us + duracao_us;
    executar_segmento(luz, curva_transicao(luz->origem, destino, alvo_us, FADE_US), duracao_us);
    if (alvo_us >= FADE_US) {
        luz->modo = MODO_FIXO;
        ESP_LOGI(TAG, "Transicao: pedida %d ms, medida %d ms, duty %lu/%u", CONFIG_LAB06_FADE_MS,
                 (int)((esp_timer_get_time() - luz->inicio_us) / 1000), (unsigned long)luz->duty,
                 PWM_DUTY_MAX);
    }
}

static void task_luz(void *arg)
{
    ESP_ERROR_CHECK(configurar_pwm());
    ESP_LOGI(TAG, "GPIO%d, PWM de %lu Hz (pedido: %d), %d bits, ISR no Core %d", LED_GPIO,
             (unsigned long)ledc_get_freq(PWM_MODO, PWM_TIMER), PWM_FREQ_HZ, PWM_BITS,
             (int)xPortGetCoreID());

    luz_t luz = { .modo = MODO_FIXO };
    while (true) {
        // Parada, dorme ate o proximo comando; em um efeito, so consulta a fila.
        const TickType_t espera = luz.modo == MODO_FIXO ? portMAX_DELAY : 0;
        mensagem_t msg;
        if (xQueueReceive(s_fila, &msg, espera) == pdTRUE) {
            tratar_comando(&luz, &msg);
        }
        if (luz.modo != MODO_FIXO) {
            avancar_efeito(&luz);
        }
    }
}

esp_err_t luz_iniciar(void)
{
    s_fila = xQueueCreate(LUZ_FILA_TAMANHO, sizeof(mensagem_t));
    ESP_RETURN_ON_FALSE(s_fila != NULL, ESP_ERR_NO_MEM, TAG, "criar fila");
    if (xTaskCreatePinnedToCore(task_luz, "luz", LUZ_STACK, NULL, LUZ_PRIORIDADE, &s_task,
                                APP_NUCLEO) != pdPASS) {
        vQueueDelete(s_fila);
        s_fila = NULL;
        ESP_LOGE(TAG, "Sem memoria para a task luz");
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t luz_enviar(luz_comando_t comando)
{
    const mensagem_t msg = { .comando = comando, .enviado_us = esp_timer_get_time() };
    return xQueueSend(s_fila, &msg, 0) == pdTRUE ? ESP_OK : ESP_ERR_TIMEOUT;
}
