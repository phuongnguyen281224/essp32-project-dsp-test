#pragma once

#include <stdint.h>

// LED RGB tích hợp trên board. Gọi board_led_init() một lần trước khi đặt màu.
void board_led_init(void);
void board_led_set(uint32_t red, uint32_t green, uint32_t blue);
