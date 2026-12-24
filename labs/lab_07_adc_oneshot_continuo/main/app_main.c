#include "esp_err.h"

#include "aquisicao.h"

void app_main(void)
{
    ESP_ERROR_CHECK(aquisicao_iniciar());
}
