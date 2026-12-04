#pragma once

#include <stdint.h>

#include "esp_err.h"

#define BOARD_LCD_WIDTH 240
#define BOARD_LCD_HEIGHT 240

// Đổi màu 8 bit mỗi kênh sang RGB565, đảo byte vì ST7789 nhận byte cao trước.
static inline uint16_t board_lcd_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    const uint16_t color = (uint16_t)(((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3));
    return (uint16_t)((color >> 8) | (color << 8));
}

// Khởi tạo SPI2, ST7789 và đèn nền. Gọi một lần.
esp_err_t board_lcd_init(void);

// Bắt đầu gửi cả khung 240x240 rồi trả về ngay. Không sửa bộ đệm tới khi board_lcd_wait_frame() xong.
esp_err_t board_lcd_start_frame(const uint16_t *frame);
esp_err_t board_lcd_wait_frame(void);

// Vẽ cả khung 240x240 và chờ DMA xong. Bộ đệm phải nằm trong RAM dùng được DMA.
esp_err_t board_lcd_draw_frame(const uint16_t *frame);
