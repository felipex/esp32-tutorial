#include "led_driver.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "sdkconfig.h"

static const char *TAG = "LED_DRIVER";

static bool s_initialized;
static bool s_state;

static uint32_t level_for(bool on)
{
#ifdef CONFIG_LED_DRIVER_ACTIVE_HIGH
    return on ? 1U : 0U;
#else
    return on ? 0U : 1U;
#endif
}

static void log_not_initialized(void)
{
    ESP_LOGE(TAG, "Driver nao inicializado; chame led_driver_init() antes");
}

esp_err_t led_driver_init(void)
{
    const gpio_num_t gpio = (gpio_num_t)CONFIG_LED_DRIVER_GPIO;

    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << CONFIG_LED_DRIVER_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    esp_err_t err = gpio_config(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao configurar GPIO%d: %s",
                 CONFIG_LED_DRIVER_GPIO, esp_err_to_name(err));
        return err;
    }

    s_state = false;
    err = gpio_set_level(gpio, level_for(s_state));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao apagar LED no GPIO%d: %s",
                 CONFIG_LED_DRIVER_GPIO, esp_err_to_name(err));
        return err;
    }

    s_initialized = true;
    ESP_LOGI(TAG, "LED inicializado no GPIO%d (%s)",
             CONFIG_LED_DRIVER_GPIO,
#ifdef CONFIG_LED_DRIVER_ACTIVE_HIGH
             "ativo alto"
#else
             "ativo baixo"
#endif
    );
    return ESP_OK;
}

esp_err_t led_driver_set(bool on)
{
    if (!s_initialized) {
        log_not_initialized();
        return ESP_ERR_INVALID_STATE;
    }

    esp_err_t err = gpio_set_level((gpio_num_t)CONFIG_LED_DRIVER_GPIO, level_for(on));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao escrever GPIO%d: %s",
                 CONFIG_LED_DRIVER_GPIO, esp_err_to_name(err));
        return err;
    }

    s_state = on;
    return ESP_OK;
}

esp_err_t led_driver_on(void)
{
    return led_driver_set(true);
}

esp_err_t led_driver_off(void)
{
    return led_driver_set(false);
}

esp_err_t led_driver_toggle(void)
{
    return led_driver_set(!s_state);
}

bool led_driver_get_state(void)
{
    return s_state;
}
