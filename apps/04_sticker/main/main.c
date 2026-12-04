// Chú mèo hoạt hình trên màn ST7789.
#include <inttypes.h>
#include <stdint.h>

#include "board_lcd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sticker.h"

#define USB_READY_MS 1500
#define REPORT_FRAMES 60
#define MIN_FPS 15

static const char *TAG = "sticker";
int64_t g_render_us;
int32_t g_fps;

static void __attribute__((noinline)) report_result(void)
{
    if (g_fps >= MIN_FPS) {
        ESP_LOGI(TAG, "PASS: %" PRId32 " khung/giây, vẽ một khung %" PRId64 " us", g_fps, g_render_us);
    } else {
        ESP_LOGE(TAG, "FAIL: chỉ %" PRId32 " khung/giây, vẽ một khung %" PRId64 " us", g_fps, g_render_us);
    }
}

void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(USB_READY_MS));
    uint16_t *frames[2]; // vẽ khung này trong lúc DMA gửi khung kia
    for (int i = 0; i < 2; i++) {
        frames[i] = heap_caps_malloc(BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!frames[i]) {
            ESP_LOGE(TAG, "FAIL: không đủ RAM cho khung hình");
            return;
        }
    }
    ESP_ERROR_CHECK(board_lcd_init());

    int64_t mark = esp_timer_get_time();
    for (uint32_t count = 1;; count++) {
        const int64_t start = esp_timer_get_time();
        uint16_t *frame = frames[count % 2];
        sticker_render(frame, (float)(start / 1000) / 1000.0f);
        g_render_us = esp_timer_get_time() - start;
        if (count > 1) {
            ESP_ERROR_CHECK(board_lcd_wait_frame()); // chờ DMA nên tác vụ idle vẫn được chạy
        }
        ESP_ERROR_CHECK(board_lcd_start_frame(frame));
        if (count % REPORT_FRAMES == 0) {
            const int64_t now = esp_timer_get_time();
            g_fps = (int32_t)(REPORT_FRAMES * 1000000LL / (now - mark));
            mark = now;
            report_result();
        }
    }
}
