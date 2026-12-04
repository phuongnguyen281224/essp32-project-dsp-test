/**
 * @file sticker.h
 * @brief Giao diện bộ vẽ đồ họa 2D thuần phần mềm (Software Rasterizer) cho hoạt hình chú mèo.
 *
 * Tách riêng logic toán học dựng hình khỏi vòng lặp RTOS/DMA ở `main.c`.
 * Trong file cài đặt (`sticker.c`), việc include `board_lcd.h` chỉ dùng để lấy kích thước
 * màn hình và hàm inline đóng gói màu `board_lcd_rgb()`, không thực hiện giao tiếp phần cứng.
 */
#pragma once

#include <stdint.h>

/**
 * @brief Vẽ hoàn chỉnh một khung hình chú mèo hoạt hình tại thời điểm `seconds`.
 *
 * @param[out] frame   Con trỏ tới bộ đệm 240x240 pixel định dạng RGB565 (đảo byte cho ST7789).
 * @param[in]  seconds Thời gian đã trôi qua tính bằng giây (điều khiển pha nhún, vẫy đuôi, chớp mắt, tim bay).
 */
void sticker_render(uint16_t *frame, float seconds);
