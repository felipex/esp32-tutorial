#include <stdint.h>

#include "esp_err.h"
#include "esp_log.h"

#include "autoteste.h"
#include "botao.h"
#include "luz.h"

static const char *TAG = "LAB06";

// Roda na task "botao": so traduz o evento em comando.
static void ao_evento_do_botao(uint32_t eventos)
{
    esp_err_t err = ESP_OK;
    if (eventos & BOTAO_CLIQUE) {
        err = luz_enviar(LUZ_AVANCAR);
    } else if (eventos & BOTAO_LONGO) {
        err = luz_enviar(LUZ_RESPIRAR);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Fila da luz cheia: comando descartado");
    }
}

void app_main(void)
{
    // A luz vem antes: o botao ja pode enviar comandos assim que inicia.
    ESP_ERROR_CHECK(luz_iniciar());
    ESP_ERROR_CHECK(botao_iniciar(ao_evento_do_botao));
    ESP_ERROR_CHECK(autoteste_iniciar());
    ESP_LOGI(TAG, "Lab 06 iniciado: clique muda o brilho, toque longo liga o efeito respirar");
}
