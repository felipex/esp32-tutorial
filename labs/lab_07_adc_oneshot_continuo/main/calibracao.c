#include "calibracao.h"

#include "esp_adc/adc_cali_scheme.h"
#include "esp_check.h"

#include "board_config.h"

static const char *TAG = "CALIBRACAO";

#define VREF_PADRAO_MV 1100

esp_err_t calibracao_criar(adc_unit_t unidade, adc_cali_handle_t *ret_cali)
{
    adc_cali_line_fitting_efuse_val_t origem;
    ESP_RETURN_ON_ERROR(adc_cali_scheme_line_fitting_check_efuse(&origem), TAG, "ler eFuse");
    switch (origem) {
    case ADC_CALI_LINE_FITTING_EFUSE_VAL_EFUSE_TP:
        ESP_LOGI(TAG, "Usando dois pontos gravados no eFuse");
        break;
    case ADC_CALI_LINE_FITTING_EFUSE_VAL_EFUSE_VREF:
        ESP_LOGI(TAG, "Usando o Vref gravado no eFuse");
        break;
    default:
        ESP_LOGW(TAG, "Sem dado no eFuse: usando Vref de %d mV, com exatidao menor",
                 VREF_PADRAO_MV);
        break;
    }

    const adc_cali_line_fitting_config_t config = {
        .unit_id = unidade,
        .atten = ADC_ENTRADA_ATENUACAO,
        .bitwidth = ADC_ENTRADA_BITS,
        .default_vref = VREF_PADRAO_MV,
    };
    return adc_cali_create_scheme_line_fitting(&config, ret_cali);
}

int calibracao_mv(adc_cali_handle_t cali, uint32_t bruto)
{
    int mv = 0;
    return adc_cali_raw_to_voltage(cali, (int)bruto, &mv) == ESP_OK ? mv : -1;
}
