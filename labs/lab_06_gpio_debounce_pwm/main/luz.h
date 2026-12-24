#pragma once

#include "esp_err.h"

typedef enum {
    LUZ_AVANCAR,   ///< proximo nivel; se estiver respirando, volta ao ultimo nivel
    LUZ_RESPIRAR,  ///< liga ou desliga o efeito
} luz_comando_t;

/** @brief Cria a fila e a task da luz, unica dona do LEDC. */
esp_err_t luz_iniciar(void);

/**
 * @brief Envia um comando sem bloquear.
 * @return ESP_OK ou ESP_ERR_TIMEOUT se a fila estiver cheia
 */
esp_err_t luz_enviar(luz_comando_t comando);
