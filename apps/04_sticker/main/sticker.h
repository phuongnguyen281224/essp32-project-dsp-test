#pragma once

#include <stdint.h>

// Vẽ một khung của chú mèo vào bộ đệm 240x240 RGB565. seconds là thời gian đã trôi qua.
// C thuần, không gọi phần cứng.
void sticker_render(uint16_t *frame, float seconds);
