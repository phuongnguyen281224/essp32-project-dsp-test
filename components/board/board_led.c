#include "board_led.h"

#include "esp_err.h"
#include "led_strip.h"

#define RGB_LED_GPIO 48

static led_strip_handle_t s_led;

void board_led_init(void)
{
    const led_strip_config_t strip_config = {.strip_gpio_num = RGB_LED_GPIO, .max_leds = 1};
    const led_strip_rmt_config_t rmt_config = {.resolution_hz = 10 * 1000 * 1000};
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &s_led));
}

void board_led_set(uint32_t red, uint32_t green, uint32_t blue)
{
    ESP_ERROR_CHECK(led_strip_set_pixel(s_led, 0, red, green, blue));
    ESP_ERROR_CHECK(led_strip_refresh(s_led));
}
