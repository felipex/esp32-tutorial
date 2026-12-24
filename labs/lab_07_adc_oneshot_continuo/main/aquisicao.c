#include "aquisicao.h"

#include <stdint.h>

#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"
#include "calibracao.h"
#include "leitura_continua.h"
#include "leitura_oneshot.h"

static const char *TAG = "LAB07";

static void relatar_falha(const char *fase, esp_err_t err)
{
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Fase %s interrompida: %s", fase, esp_err_to_name(err));
    }
}

static void task_aquisicao(void *arg)
{
    adc_unit_t unidade;
    adc_channel_t canal;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(ADC_ENTRADA_GPIO, &unidade, &canal));
    ESP_LOGI(TAG, "Entrada: GPIO%d (ADC%d, canal %d)", ADC_ENTRADA_GPIO, (int)unidade + 1,
             (int)canal);

    adc_cali_handle_t cali = NULL;
    ESP_ERROR_CHECK(calibracao_criar(unidade, &cali));

    for (uint32_t ciclo = 1;; ciclo++) {
        ESP_LOGI(TAG, "--- Ciclo %lu ---", (unsigned long)ciclo);
        // Uma unidade de ADC so aceita um modo por vez: cada fase libera tudo
        // o que criou antes de a outra comecar.
        relatar_falha("oneshot", leitura_oneshot_executar(unidade, canal, cali));
        relatar_falha("continua", leitura_continua_executar(unidade, canal, cali));
        ESP_LOGI(TAG, "Heap interno livre: %u bytes | folga da stack: %u bytes",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 (unsigned)uxTaskGetStackHighWaterMark(NULL));
        vTaskDelay(pdMS_TO_TICKS(PAUSA_MS));
    }
}

esp_err_t aquisicao_iniciar(void)
{
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(task_aquisicao, "aquisicao", AQUISICAO_STACK, NULL,
                                                AQUISICAO_PRIORIDADE, NULL, APP_NUCLEO) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "criar task aquisicao");
    return ESP_OK;
}
