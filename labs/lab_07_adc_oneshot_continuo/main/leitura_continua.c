#include "leitura_continua.h"

#include <stdbool.h>
#include <stdint.h>

#include "esp_adc/adc_continuous.h"
#include "esp_attr.h"
#include "esp_check.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "soc/soc_caps.h"

#include "amostras.h"
#include "board_config.h"
#include "calibracao.h"
#include "sinal_teste.h"

static const char *TAG = "CONTINUO";

#define AMOSTRAS_POR_BLOCO (CONTINUO_BLOCO_BYTES / SOC_ADC_DIGI_RESULT_BYTES)

// Escrito pela ISR e lido pela task; instante_us tem 64 bits e exige o spinlock.
typedef struct {
    uint32_t blocos;       // convertidos pelo hardware, lidos ou nao
    uint32_t perdidos;     // descartados com o pool cheio
    int64_t instante_us;   // fim do ultimo bloco
} contadores_t;

static TaskHandle_t s_task;
static contadores_t s_contadores;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;

// Estaticos: grandes demais para a stack, e o tamanho e fixo.
static uint8_t s_bloco[CONTINUO_BLOCO_BYTES];
static adc_continuous_data_t s_dados[AMOSTRAS_POR_BLOCO];

static bool IRAM_ATTR ao_converter(adc_continuous_handle_t adc,
                                   const adc_continuous_evt_data_t *evento, void *arg)
{
    BaseType_t acordou = pdFALSE;
    const int64_t agora = esp_timer_get_time();
    portENTER_CRITICAL_ISR(&s_mux);
    s_contadores.blocos++;
    s_contadores.instante_us = agora;
    portEXIT_CRITICAL_ISR(&s_mux);
    vTaskNotifyGiveFromISR(s_task, &acordou);
    return acordou == pdTRUE;
}

static bool IRAM_ATTR ao_estourar(adc_continuous_handle_t adc,
                                  const adc_continuous_evt_data_t *evento, void *arg)
{
    portENTER_CRITICAL_ISR(&s_mux);
    s_contadores.perdidos++;
    portEXIT_CRITICAL_ISR(&s_mux);
    return false;
}

static contadores_t ler_contadores(void)
{
    portENTER_CRITICAL(&s_mux);
    const contadores_t c = s_contadores;
    portEXIT_CRITICAL(&s_mux);
    return c;
}

static esp_err_t configurar(adc_continuous_handle_t adc, adc_unit_t unidade, adc_channel_t canal)
{
    adc_digi_pattern_config_t padrao = {
        .atten = ADC_ENTRADA_ATENUACAO,
        .channel = canal,
        .unit = unidade,
        .bit_width = ADC_ENTRADA_BITS,
    };
    const adc_continuous_config_t config = {
        .pattern_num = 1,
        .adc_pattern = &padrao,
        .sample_freq_hz = CONFIG_LAB07_TAXA_HZ,
        .conv_mode = ADC_CONV_SINGLE_UNIT_1,
    };
    const adc_continuous_evt_cbs_t callbacks = {
        .on_conv_done = ao_converter,
        .on_pool_ovf = ao_estourar,
    };
    ESP_RETURN_ON_ERROR(adc_continuous_config(adc, &config), TAG, "configurar ADC");
    ESP_RETURN_ON_ERROR(adc_continuous_register_event_callbacks(adc, &callbacks, NULL), TAG,
                        "registrar callbacks");
    return ESP_OK;
}

static esp_err_t processar_bloco(adc_continuous_handle_t adc, uint32_t bytes, amostras_t *a)
{
    uint32_t n = 0;
    ESP_RETURN_ON_ERROR(adc_continuous_parse_data(adc, s_bloco, bytes, s_dados, &n), TAG,
                        "interpretar bloco");
    for (uint32_t i = 0; i < n; i++) {
        if (s_dados[i].valid) {
            amostras_adicionar(a, s_dados[i].raw_data);
        }
    }
    return ESP_OK;
}

static void relatar(const amostras_t *a, const contadores_t *antes, const contadores_t *agora,
                    adc_cali_handle_t cali)
{
    // Instantes da ISR: a taxa nao depende de quando a task le os blocos.
    const int64_t intervalo_us = agora->instante_us - antes->instante_us;
    const uint32_t blocos = agora->blocos - antes->blocos;
    const uint32_t taxa =
        intervalo_us > 0 ? (uint32_t)((int64_t)blocos * AMOSTRAS_POR_BLOCO * 1000000 / intervalo_us)
                         : 0;
    ESP_LOGI(TAG, "%lu amostras | %lu Hz | media %d mV, min %d mV, max %d mV | blocos perdidos: %lu",
             (unsigned long)a->n, (unsigned long)taxa, calibracao_mv(cali, amostras_media(a)),
             calibracao_mv(cali, a->minimo), calibracao_mv(cali, a->maximo),
             (unsigned long)(agora->perdidos - antes->perdidos));
}

static esp_err_t consumir(adc_continuous_handle_t adc, adc_cali_handle_t cali)
{
    // O primeiro bloco marca o inicio da medida de taxa.
    if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(CONTINUO_ESPERA_MS)) == 0) {
        return ESP_ERR_TIMEOUT;
    }
    contadores_t antes = ler_contadores();
    const int64_t fim_us = antes.instante_us + CONFIG_LAB07_DURACAO_S * 1000000LL;
    amostras_t a;
    amostras_iniciar(&a);

    while (true) {
        uint32_t bytes = 0;
        const esp_err_t err = adc_continuous_read(adc, s_bloco, sizeof(s_bloco), &bytes, 0);
        if (err == ESP_ERR_TIMEOUT) {
            // Pool vazio: dorme ate o proximo bloco.
            if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(CONTINUO_ESPERA_MS)) == 0) {
                return ESP_ERR_TIMEOUT;
            }
            continue;
        }
        ESP_RETURN_ON_ERROR(err, TAG, "ler pool");
        ESP_RETURN_ON_ERROR(processar_bloco(adc, bytes, &a), TAG, "processar bloco");
#if CONFIG_LAB07_CONSUMIDOR_LENTO
        vTaskDelay(pdMS_TO_TICKS(CONSUMIDOR_ATRASO_MS));
#endif

        const contadores_t agora = ler_contadores();
        if (agora.instante_us - antes.instante_us >= CONTINUO_RELATORIO_US) {
            relatar(&a, &antes, &agora, cali);
            amostras_iniciar(&a);
            antes = agora;
            if (agora.instante_us >= fim_us) {
                return ESP_OK;
            }
        }
    }
}

esp_err_t leitura_continua_executar(adc_unit_t unidade, adc_channel_t canal, adc_cali_handle_t cali)
{
    const adc_continuous_handle_cfg_t config = {
        .max_store_buf_size = CONTINUO_BLOCO_BYTES * CONTINUO_BLOCOS_NO_POOL,
        .conv_frame_size = CONTINUO_BLOCO_BYTES,
    };
    adc_continuous_handle_t adc = NULL;
    esp_err_t ret = adc_continuous_new_handle(&config, &adc);
    if (ret == ESP_ERR_NOT_FOUND) {
        ESP_LOGE(TAG, "I2S0 ocupado: no ESP32 o ADC continuo depende dele");
    }
    ESP_RETURN_ON_ERROR(ret, TAG, "criar ADC continuo");

    bool iniciado = false;
    ESP_GOTO_ON_ERROR(configurar(adc, unidade, canal), fim, TAG, "configuracao");
    ESP_GOTO_ON_ERROR(sinal_seno_iniciar(), fim, TAG, "iniciar senoide");

    s_task = xTaskGetCurrentTaskHandle();
    portENTER_CRITICAL(&s_mux);
    s_contadores = (contadores_t) { 0 };
    portEXIT_CRITICAL(&s_mux);
    ulTaskNotifyTake(pdTRUE, 0);

    ESP_GOTO_ON_ERROR(adc_continuous_start(adc), fim, TAG, "iniciar conversao");
    iniciado = true;
    ret = consumir(adc, cali);

fim:
    if (iniciado) {
        const esp_err_t err = adc_continuous_stop(adc);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "parar ADC: %s", esp_err_to_name(err));
        }
    }
    sinal_seno_encerrar();
    const esp_err_t err = adc_continuous_deinit(adc);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "liberar ADC: %s", esp_err_to_name(err));
    }
    return ret;
}
