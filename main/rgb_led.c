/*
 * rgb_led.c
 * Control del LED RGB WS2812 (p.ej. onboard ESP32-C6) usando led_strip RMT.
 */

#include "rgb_led.h"
#include "led_strip.h"
#include "esp_log.h"

#define RGB_LED_GPIO 8
#define RGB_LED_COUNT 1

static const char *TAG = "rgb_led";
static led_strip_handle_t led_strip = NULL;

esp_err_t rgb_led_init(void)
{
    led_strip_config_t strip_cfg = {
        .strip_gpio_num = RGB_LED_GPIO,
        .max_leds = RGB_LED_COUNT,
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };

    led_strip_rmt_config_t rmt_cfg = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };

    esp_err_t ret = led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &led_strip);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error inicializando LED strip: %s", esp_err_to_name(ret));
        return ret;
    }

    led_strip_clear(led_strip);
    ESP_LOGI(TAG, "LED RGB WS2812 inicializado en GPIO %d", RGB_LED_GPIO);
    return ESP_OK;
}

void rgb_led_set(uint8_t r, uint8_t g, uint8_t b)
{
    if (led_strip == NULL) {
        ESP_LOGW(TAG, "rgb_led_set llamado antes de rgb_led_init()");
        return;
    }

    led_strip_set_pixel(led_strip, 0, r, g, b);
    led_strip_refresh(led_strip);

    ESP_LOGI(TAG, "LED -> R:%d G:%d B:%d", r, g, b);
}

void rgb_led_off(void)
{
    if (led_strip == NULL) {
        return;
    }

    led_strip_clear(led_strip);
    ESP_LOGI(TAG, "LED apagado");
}



