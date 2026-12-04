// Kiểm tra màn hình ST7789: đỏ, xanh lá, xanh dương, rồi ảnh có viền, ô góc và dải màu.
#include <inttypes.h>
#include <stdint.h>

#include "board_lcd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define FRAME_PIXELS (BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT)
#define BAR_COUNT 8
#define CORNER_SIZE 40
#define COLOR_HOLD_MS 1500
#define PATTERN_HOLD_MS 6000
#define USB_READY_MS 1500
// 115200 byte ở 20 MHz mất 46,1 ms. Nhanh hơn nghĩa là thiếu dữ liệu, chậm hơn 60 ms là bus bị nghẽn.
#define FRAME_MIN_US 46000
#define FRAME_MAX_US 60000

static const char *TAG = "lcd";
int64_t g_frame_us;
static uint16_t *s_frame;

static void fill(uint16_t color)
{
    for (int i = 0; i < FRAME_PIXELS; i++) {
        s_frame[i] = color;
    }
}

static uint16_t pattern_pixel(int x, int y)
{
    const uint16_t bars[BAR_COUNT] = {
        board_lcd_rgb(255, 255, 255), board_lcd_rgb(255, 255, 0), board_lcd_rgb(0, 255, 255), board_lcd_rgb(0, 255, 0),
        board_lcd_rgb(255, 0, 255),   board_lcd_rgb(255, 0, 0),   board_lcd_rgb(0, 0, 255),   board_lcd_rgb(0, 0, 0),
    };
    const int last_x = BOARD_LCD_WIDTH - 1;
    const int last_y = BOARD_LCD_HEIGHT - 1;
    if (x == 0 || y == 0 || x == last_x || y == last_y) {
        return board_lcd_rgb(255, 255, 255);
    }
    if (y < CORNER_SIZE && x < CORNER_SIZE) {
        return board_lcd_rgb(255, 0, 0); // góc trên trái: đỏ
    }
    if (y < CORNER_SIZE && x > last_x - CORNER_SIZE) {
        return board_lcd_rgb(0, 255, 0); // góc trên phải: xanh lá
    }
    if (y > last_y - CORNER_SIZE && x < CORNER_SIZE) {
        return board_lcd_rgb(0, 0, 255); // góc dưới trái: xanh dương
    }
    if (y < CORNER_SIZE || y > last_y - CORNER_SIZE) {
        return board_lcd_rgb(0, 0, 0);
    }
    return bars[x * BAR_COUNT / BOARD_LCD_WIDTH];
}

static void draw_pattern(void)
{
    for (int y = 0; y < BOARD_LCD_HEIGHT; y++) {
        for (int x = 0; x < BOARD_LCD_WIDTH; x++) {
            s_frame[y * BOARD_LCD_WIDTH + x] = pattern_pixel(x, y);
        }
    }
}

static void __attribute__((noinline)) report_result(void)
{
    if (g_frame_us >= FRAME_MIN_US && g_frame_us <= FRAME_MAX_US) {
        ESP_LOGI(TAG, "PASS: SPI gửi xong một khung trong %" PRId64 " us (không xác nhận được hình trên màn)", g_frame_us);
    } else {
        ESP_LOGE(TAG, "FAIL: một khung mất %" PRId64 " us", g_frame_us);
    }
}

static void show(int hold_ms)
{
    const int64_t start = esp_timer_get_time();
    ESP_ERROR_CHECK(board_lcd_draw_frame(s_frame));
    g_frame_us = esp_timer_get_time() - start;
    vTaskDelay(pdMS_TO_TICKS(hold_ms));
}

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(USB_READY_MS));
    s_frame = heap_caps_malloc(FRAME_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_frame) {
        ESP_LOGE(TAG, "FAIL: không đủ RAM cho khung hình");
        return;
    }
    ESP_ERROR_CHECK(board_lcd_init());

    while (true) {
        fill(board_lcd_rgb(255, 0, 0));
        show(COLOR_HOLD_MS);
        fill(board_lcd_rgb(0, 255, 0));
        show(COLOR_HOLD_MS);
        fill(board_lcd_rgb(0, 0, 255));
        show(COLOR_HOLD_MS);
        draw_pattern();
        show(PATTERN_HOLD_MS);
        report_result();
    }
}
