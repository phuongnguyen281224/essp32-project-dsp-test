#include "board_lcd.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define LCD_SCL_GPIO 17
#define LCD_SDA_GPIO 16
#define LCD_RES_GPIO 15
#define LCD_DC_GPIO 7
#define LCD_BLK_GPIO 6
#define LCD_SPI_HOST SPI2_HOST
#define LCD_CLOCK_HZ (20 * 1000 * 1000)
#define FRAME_TIMEOUT_MS 500

static const char *TAG = "board_lcd";
static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_frame_done;

static bool on_frame_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *context)
{
    BaseType_t has_woken = pdFALSE;
    xSemaphoreGiveFromISR(s_frame_done, &has_woken);
    return has_woken == pdTRUE;
}

esp_err_t board_lcd_init(void)
{
    s_frame_done = xSemaphoreCreateBinary();
    ESP_RETURN_ON_FALSE(s_frame_done, ESP_ERR_NO_MEM, TAG, "semaphore");

    const gpio_config_t backlight = {.pin_bit_mask = 1ULL << LCD_BLK_GPIO, .mode = GPIO_MODE_OUTPUT};
    ESP_RETURN_ON_ERROR(gpio_config(&backlight), TAG, "blk");
    ESP_RETURN_ON_ERROR(gpio_set_level(LCD_BLK_GPIO, 0), TAG, "blk");

    const spi_bus_config_t bus = {
        .sclk_io_num = LCD_SCL_GPIO,
        .mosi_io_num = LCD_SDA_GPIO,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * sizeof(uint16_t),
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi");

    // Module không có chân CS nên phải dùng SPI mode 3 (SCL nghỉ ở mức cao).
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = -1,
        .dc_gpio_num = LCD_DC_GPIO,
        .spi_mode = 3,
        .pclk_hz = LCD_CLOCK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_frame_done,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io_config, &io), TAG, "io");

    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_RES_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io, &panel_config, &s_panel), TAG, "panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel, true), TAG, "invert"); // tấm IPS cần đảo màu
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), TAG, "on");
    return gpio_set_level(LCD_BLK_GPIO, 1);
}

esp_err_t board_lcd_start_frame(const uint16_t *frame)
{
    return esp_lcd_panel_draw_bitmap(s_panel, 0, 0, BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT, frame);
}

esp_err_t board_lcd_wait_frame(void)
{
    const bool is_done = xSemaphoreTake(s_frame_done, pdMS_TO_TICKS(FRAME_TIMEOUT_MS)) == pdTRUE;
    return is_done ? ESP_OK : ESP_ERR_TIMEOUT;
}

esp_err_t board_lcd_draw_frame(const uint16_t *frame)
{
    ESP_RETURN_ON_ERROR(board_lcd_start_frame(frame), TAG, "draw");
    return board_lcd_wait_frame();
}
