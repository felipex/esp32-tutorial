#include "sinal_teste.h"

#include "sdkconfig.h"

#if CONFIG_LAB07_SINAL_INTERNO

#include "driver/dac_cosine.h"
#include "driver/dac_oneshot.h"
#include "esp_check.h"

#include "board_config.h"

static const char *TAG = "SINAL";

static dac_oneshot_handle_t s_nivel;
static dac_cosine_handle_t s_seno;

static void relatar(const char *acao, esp_err_t err)
{
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "%s: %s", acao, esp_err_to_name(err));
    }
}

esp_err_t sinal_nivel_iniciar(void)
{
    const dac_oneshot_config_t config = { .chan_id = DAC_CANAL };
    return dac_oneshot_new_channel(&config, &s_nivel);
}

esp_err_t sinal_nivel_definir(uint8_t valor)
{
    return dac_oneshot_output_voltage(s_nivel, valor);
}

void sinal_nivel_encerrar(void)
{
    if (s_nivel != NULL) {
        relatar("liberar DAC oneshot", dac_oneshot_del_channel(s_nivel));
        s_nivel = NULL;
    }
}

esp_err_t sinal_seno_iniciar(void)
{
    // dac_cosine nao usa DMA. O dac_continuous disputaria o I2S0 com o ADC.
    const dac_cosine_config_t config = {
        .chan_id = DAC_CANAL,
        .freq_hz = CONFIG_LAB07_SENO_HZ,
        .clk_src = DAC_COSINE_CLK_SRC_DEFAULT,
        .atten = DAC_COSINE_ATTEN_DB_6,  // a amplitude cheia sairia da faixa util do ADC
        .phase = DAC_COSINE_PHASE_0,
        .offset = 0,
        .flags.force_set_freq = true,
    };
    ESP_RETURN_ON_ERROR(dac_cosine_new_channel(&config, &s_seno), TAG, "criar senoide");
    const esp_err_t err = dac_cosine_start(s_seno);
    if (err != ESP_OK) {
        relatar("liberar senoide", dac_cosine_del_channel(s_seno));
        s_seno = NULL;
    }
    return err;
}

void sinal_seno_encerrar(void)
{
    if (s_seno != NULL) {
        relatar("parar senoide", dac_cosine_stop(s_seno));
        relatar("liberar senoide", dac_cosine_del_channel(s_seno));
        s_seno = NULL;
    }
}

#else

esp_err_t sinal_nivel_iniciar(void)
{
    return ESP_OK;
}

esp_err_t sinal_nivel_definir(uint8_t valor)
{
    return ESP_OK;
}

void sinal_nivel_encerrar(void)
{
}

esp_err_t sinal_seno_iniciar(void)
{
    return ESP_OK;
}

void sinal_seno_encerrar(void)
{
}

#endif
