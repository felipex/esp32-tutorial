#include "autoteste.h"

#include "sdkconfig.h"

#if CONFIG_LAB06_AUTOTESTE

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "board_config.h"
#include "botao.h"

static const char *TAG = "AUTOTESTE";

#define RODADAS             10
#define PARTIDA_MS          500
#define CURTO_MS            (CONFIG_LAB06_DEBOUNCE_MS * 2 + 20)
#define LONGO_MS            (CONFIG_LAB06_LONGO_MS + CONFIG_LAB06_DEBOUNCE_MS + 50)
#define REPOUSO_MS          (CONFIG_LAB06_DEBOUNCE_MS * 2 + 150)
#define PULSO_US            (CONFIG_LAB06_DEBOUNCE_MS * 1000 / 2)

_Static_assert(CURTO_MS + CONFIG_LAB06_DEBOUNCE_MS < CONFIG_LAB06_LONGO_MS,
               "toque longo curto demais para o autoteste");

typedef struct {
    const char *nome;
    uint32_t cliques;  // esperados
    uint32_t longos;   // esperados
} caso_t;

// Larguras irregulares, como as de um contato mecanico.
static const uint32_t REPIQUES_US[] = { 150, 900, 80, 1700, 300, 50, 1200, 400, 2500, 200 };
#define NUM_REPIQUES (sizeof(REPIQUES_US) / sizeof(REPIQUES_US[0]))

static uint32_t s_bordas_geradas;

static void nivel(int valor)
{
    // GPIO validado na inicializacao: gpio_set_level nao falha aqui.
    (void)gpio_set_level(BOTAO_GPIO, valor);
    s_bordas_geradas++;
}

// Termina no nivel pedido, depois de varias idas e voltas.
static void mudar_com_repique(int valor)
{
    for (size_t i = 0; i < NUM_REPIQUES; i++) {
        nivel(i % 2 == 0 ? valor : !valor);
        esp_rom_delay_us(REPIQUES_US[i]);
    }
    nivel(valor);
}

static void toque(bool repique, uint32_t duracao_ms)
{
    if (repique) {
        mudar_com_repique(0);
    } else {
        nivel(0);
    }
    vTaskDelay(pdMS_TO_TICKS(duracao_ms));
    if (repique) {
        mudar_com_repique(1);
    } else {
        nivel(1);
    }
}

static void pulso(void)
{
    nivel(0);
    esp_rom_delay_us(PULSO_US);
    nivel(1);
}

static bool conferir(const caso_t *caso, const botao_contadores_t *antes)
{
    const botao_contadores_t agora = botao_contadores();
    const uint32_t toques = caso->cliques + caso->longos;
    const uint32_t pressionados = agora.pressionados - antes->pressionados;
    const uint32_t soltos = agora.soltos - antes->soltos;
    const uint32_t cliques = agora.cliques - antes->cliques;
    const uint32_t longos = agora.longos - antes->longos;
    const bool ok = pressionados == toques && soltos == toques && cliques == caso->cliques &&
                    longos == caso->longos;
    if (!ok) {
        ESP_LOGE(TAG, "%s: pressionados %lu, soltos %lu, cliques %lu, longos %lu", caso->nome,
                 (unsigned long)pressionados, (unsigned long)soltos, (unsigned long)cliques,
                 (unsigned long)longos);
    }
    return ok;
}

static void task_autoteste(void *arg)
{
    static const caso_t CASOS[] = {
        { "toque curto limpo", 1, 0 },
        { "toque curto com repique", 1, 0 },
        { "pulso curto demais", 0, 0 },
        { "toque longo com repique", 0, 1 },
    };
    const size_t num_casos = sizeof(CASOS) / sizeof(CASOS[0]);

    vTaskDelay(pdMS_TO_TICKS(PARTIDA_MS));
    ESP_LOGW(TAG, "Autoteste no GPIO%d: nao ligue nada a este pino", BOTAO_GPIO);

    const botao_contadores_t inicio = botao_contadores();
    uint32_t falhas = 0;
    for (int rodada = 0; rodada < RODADAS; rodada++) {
        for (size_t i = 0; i < num_casos; i++) {
            const botao_contadores_t antes = botao_contadores();
            switch (i) {
            case 0:
                toque(false, CURTO_MS);
                break;
            case 1:
                toque(true, CURTO_MS);
                break;
            case 2:
                pulso();
                break;
            default:
                toque(true, LONGO_MS);
                break;
            }
            vTaskDelay(pdMS_TO_TICKS(REPOUSO_MS));
            falhas += conferir(&CASOS[i], &antes) ? 0 : 1;
        }
    }

    const botao_contadores_t fim = botao_contadores();
    ESP_LOGI(TAG, "Esperado: %d cliques e %d longos | obtido: %lu cliques e %lu longos",
             RODADAS * 2, RODADAS, (unsigned long)(fim.cliques - inicio.cliques),
             (unsigned long)(fim.longos - inicio.longos));
    ESP_LOGI(TAG, "Bordas geradas: %lu | contadas pela ISR: %lu", (unsigned long)s_bordas_geradas,
             (unsigned long)(fim.bordas - inicio.bordas));
    if (falhas == 0) {
        ESP_LOGI(TAG, "PASSOU: %d casos", (int)(RODADAS * num_casos));
    } else {
        ESP_LOGE(TAG, "FALHOU: %lu de %d casos", (unsigned long)falhas, (int)(RODADAS * num_casos));
    }
    vTaskDelete(NULL);
}

esp_err_t autoteste_iniciar(void)
{
    ESP_RETURN_ON_FALSE(xTaskCreatePinnedToCore(task_autoteste, "autoteste", AUTOTESTE_STACK, NULL,
                                                AUTOTESTE_PRIORIDADE, NULL,
                                                AUTOTESTE_NUCLEO) == pdPASS,
                        ESP_ERR_NO_MEM, TAG, "criar task autoteste");
    return ESP_OK;
}

#else

esp_err_t autoteste_iniciar(void)
{
    return ESP_OK;
}

#endif
