#include "led_driver.h"

#include <stdlib.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "LED_DRIVER";

struct led_driver {
    gpio_num_t gpio;
    bool active_high;
    bool state;
};

static uint32_t level_for(const struct led_driver *led, bool on)
{
    return (on == led->active_high) ? 1U : 0U;
}

esp_err_t led_driver_new(const led_driver_config_t *config, led_driver_handle_t *ret_led)
{
    ESP_RETURN_ON_FALSE(config && ret_led, ESP_ERR_INVALID_ARG, TAG, "argumento nulo");
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(config->gpio_num), ESP_ERR_INVALID_ARG, TAG,
                        "GPIO%d nao pode ser usado como saida", config->gpio_num);

    struct led_driver *led = calloc(1, sizeof(*led));
    ESP_RETURN_ON_FALSE(led, ESP_ERR_NO_MEM, TAG, "sem memoria para o LED");
    led->gpio = (gpio_num_t)config->gpio_num;
    led->active_high = config->active_high;
    led->state = false;

    const gpio_config_t io = {
        .pin_bit_mask = 1ULL << config->gpio_num,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    // Nivel definido antes de virar saida evita um pulso espurio no LED.
    esp_err_t err = gpio_set_level(led->gpio, level_for(led, false));
    if (err == ESP_OK) {
        err = gpio_config(&io);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Falha ao configurar GPIO%d: %s", config->gpio_num, esp_err_to_name(err));
        free(led);
        return err;
    }

    ESP_LOGI(TAG, "LED criado no GPIO%d (%s)", config->gpio_num,
             led->active_high ? "ativo alto" : "ativo baixo");
    *ret_led = led;
    return ESP_OK;
}

esp_err_t led_driver_delete(led_driver_handle_t led)
{
    ESP_RETURN_ON_FALSE(led, ESP_ERR_INVALID_ARG, TAG, "handle nulo");

    esp_err_t err = gpio_set_level(led->gpio, level_for(led, false));
    esp_err_t reset_err = gpio_reset_pin(led->gpio);
    if (err == ESP_OK) {
        err = reset_err;
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Falha ao liberar GPIO%d: %s", (int)led->gpio, esp_err_to_name(err));
    }

    free(led);
    return err;
}

esp_err_t led_driver_set(led_driver_handle_t led, bool on)
{
    ESP_RETURN_ON_FALSE(led, ESP_ERR_INVALID_ARG, TAG, "handle nulo");

    esp_err_t err = gpio_set_level(led->gpio, level_for(led, on));
    ESP_RETURN_ON_ERROR(err, TAG, "falha ao escrever GPIO%d", (int)led->gpio);

    led->state = on;
    return ESP_OK;
}

esp_err_t led_driver_on(led_driver_handle_t led)
{
    return led_driver_set(led, true);
}

esp_err_t led_driver_off(led_driver_handle_t led)
{
    return led_driver_set(led, false);
}

esp_err_t led_driver_toggle(led_driver_handle_t led)
{
    ESP_RETURN_ON_FALSE(led, ESP_ERR_INVALID_ARG, TAG, "handle nulo");
    return led_driver_set(led, !led->state);
}

esp_err_t led_driver_get_state(led_driver_handle_t led, bool *ret_on)
{
    ESP_RETURN_ON_FALSE(led && ret_on, ESP_ERR_INVALID_ARG, TAG, "argumento nulo");
    *ret_on = led->state;
    return ESP_OK;
}
