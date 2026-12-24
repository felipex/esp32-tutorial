#include "leitura_oneshot.h"

#include <stdbool.h>
#include <stdint.h>

#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "amostras.h"
#include "board_config.h"
#include "calibracao.h"
#include "sinal_teste.h"

static const char *TAG = "ONESHOT";

typedef struct {
    int primeira_mv;
    int media_mv;
} medida_t;

static esp_err_t medir(adc_oneshot_unit_handle_t adc, adc_channel_t canal, adc_cali_handle_t cali,
                       medida_t *ret)
{
    amostras_t a;
    amostras_iniciar(&a);
    int primeira = 0;
    for (int i = 0; i < ONESHOT_LEITURAS; i++) {
        int bruto = 0;
        ESP_RETURN_ON_ERROR(adc_oneshot_read(adc, canal, &bruto), TAG, "ler ADC");
        if (i == 0) {
            primeira = bruto;
        }
        amostras_adicionar(&a, (uint32_t)bruto);
    }
    const uint32_t media = amostras_media(&a);
    ret->primeira_mv = calibracao_mv(cali, (uint32_t)primeira);
    ret->media_mv = calibracao_mv(cali, media);
    ESP_LOGI(TAG, "1 leitura: %4d (%4d mV) | media de %d: %4lu (%4d mV) | min %lu, max %lu, desvio %.1f",
             primeira, ret->primeira_mv, ONESHOT_LEITURAS, (unsigned long)media, ret->media_mv,
             (unsigned long)a.minimo, (unsigned long)a.maximo, amostras_desvio(&a));
    return ESP_OK;
}

#if CONFIG_LAB07_SINAL_INTERNO

static const uint8_t NIVEIS_DAC[] = { 32, 72, 112, 152, 192 };
#define NUM_NIVEIS (sizeof(NIVEIS_DAC) / sizeof(NIVEIS_DAC[0]))

static int teorico_mv(uint8_t valor)
{
    return valor * DAC_VREF_MV / 255;
}

static esp_err_t medir_niveis(adc_oneshot_unit_handle_t adc, adc_channel_t canal,
                              adc_cali_handle_t cali)
{
    bool acompanhou = true;
    int anterior_mv = 0;
    for (size_t i = 0; i < NUM_NIVEIS; i++) {
        ESP_RETURN_ON_ERROR(sinal_nivel_definir(NIVEIS_DAC[i]), TAG, "ajustar DAC");
        vTaskDelay(pdMS_TO_TICKS(ONESHOT_ACOMODACAO_MS));
        ESP_LOGI(TAG, "DAC em %d (cerca de %d mV)", NIVEIS_DAC[i], teorico_mv(NIVEIS_DAC[i]));

        medida_t m;
        ESP_RETURN_ON_ERROR(medir(adc, canal, cali, &m), TAG, "medir nivel");
        if (i > 0) {
            // Margem larga: aqui so interessa se a entrada segue o DAC.
            const int degrau = teorico_mv(NIVEIS_DAC[i]) - teorico_mv(NIVEIS_DAC[i - 1]);
            const int medido = m.media_mv - anterior_mv;
            acompanhou = acompanhou && medido > degrau / 2 && medido < degrau * 3 / 2;
        }
        anterior_mv = m.media_mv;
    }
    if (acompanhou) {
        ESP_LOGI(TAG, "Jumper GPIO%d-GPIO%d detectado", DAC_GPIO, ADC_ENTRADA_GPIO);
    } else {
        ESP_LOGW(TAG, "A entrada nao acompanha o DAC: falta o jumper GPIO%d-GPIO%d? Valores sem "
                 "significado", DAC_GPIO, ADC_ENTRADA_GPIO);
    }
    return ESP_OK;
}

#else

static esp_err_t medir_niveis(adc_oneshot_unit_handle_t adc, adc_channel_t canal,
                              adc_cali_handle_t cali)
{
    medida_t m;
    return medir(adc, canal, cali, &m);
}

#endif

esp_err_t leitura_oneshot_executar(adc_unit_t unidade, adc_channel_t canal, adc_cali_handle_t cali)
{
    const adc_oneshot_unit_init_cfg_t unidade_cfg = { .unit_id = unidade };
    const adc_oneshot_chan_cfg_t canal_cfg = {
        .atten = ADC_ENTRADA_ATENUACAO,
        .bitwidth = ADC_ENTRADA_BITS,
    };
    adc_oneshot_unit_handle_t adc = NULL;
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unidade_cfg, &adc), TAG, "criar unidade");

    esp_err_t ret = ESP_OK;
    ESP_GOTO_ON_ERROR(adc_oneshot_config_channel(adc, canal, &canal_cfg), fim, TAG,
                      "configurar canal");
    ESP_GOTO_ON_ERROR(sinal_nivel_iniciar(), fim, TAG, "iniciar DAC");
    ret = medir_niveis(adc, canal, cali);

fim:
    sinal_nivel_encerrar();
    const esp_err_t err = adc_oneshot_del_unit(adc);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "liberar unidade: %s", esp_err_to_name(err));
    }
    return ret;
}
