/**
 * @file board_lcd.h
 * @brief Giao diện điều khiển màn hình LCD IPS ST7789 240x240 qua SPI + DMA.
 *
 * Cung cấp hàm chuyển đổi màu RGB888 -> RGB565 (big-endian theo chuẩn ST7789),
 * hàm khởi tạo phần cứng và hai chế độ gửi khung hình:
 * - Đồng bộ: board_lcd_draw_frame() (bắt đầu gửi rồi chờ xong).
 * - Bất đồng bộ (cho double-buffering): board_lcd_start_frame() + board_lcd_wait_frame().
 */
#pragma once

#include <stdint.h>

#include "esp_err.h"

/** Chiều rộng màn hình ST7789 tính theo pixel. */
#define BOARD_LCD_WIDTH 240
/** Chiều cao màn hình ST7789 tính theo pixel. */
#define BOARD_LCD_HEIGHT 240

/**
 * @brief Đóng gói màu 24-bit (R, G, B mỗi kênh 8 bit) sang RGB565 đã đảo byte cho ST7789.
 *
 * Quy trình bit: lấy 5 bit cao của `red` (bits 15..11), 6 bit cao của `green` (bits 10..5),
 * 5 bit cao của `blue` (bits 4..0) thành giá trị 16-bit chuẩn. Vì ESP32-S3 lưu số 16-bit
 * theo thứ tự little-endian (byte thấp trước trong RAM) nhưng màn ST7789 nhận SPI theo thứ tự
 * byte cao trước (big-endian), hàm đảo 2 byte để DMA đọc thẳng bộ đệm mà không sai màu.
 *
 * @param[in] red   Kênh Đỏ (0..255).
 * @param[in] green Kênh Xanh lá (0..255).
 * @param[in] blue  Kênh Xanh dương (0..255).
 * @return Giá trị điểm ảnh 16-bit sẵn sàng ghi vào framebuffer gửi qua DMA tới ST7789.
 */
static inline uint16_t board_lcd_rgb(uint8_t red, uint8_t green, uint8_t blue)
{
    const uint16_t color = (uint16_t)(((red & 0xF8) << 8) | ((green & 0xFC) << 3) | (blue >> 3));
    return (uint16_t)((color >> 8) | (color << 8));
}

/**
 * @brief Khởi tạo bus SPI2 (có DMA), cấu hình panel ST7789 và bật đèn nền.
 *
 * Gọi đúng một lần trước mọi lệnh vẽ khung hình.
 *
 * @return ESP_OK nếu khởi tạo thành công; mã lỗi esp_err_t nếu cấp phát tài nguyên hoặc cấu hình thất bại.
 */
esp_err_t board_lcd_init(void);

/**
 * @brief Xếp hàng truyền toàn bộ khung 240x240 pixel qua SPI DMA và trả về ngay lập tức.
 *
 * Giúp CPU làm việc khác (ví dụ vẽ khung kế tiếp vào bộ đệm thứ hai) trong lúc DMA đẩy dữ liệu.
 *
 * @warning Không được ghi đè lên vùng nhớ `frame` cho tới khi board_lcd_wait_frame() trả về ESP_OK.
 * @param[in] frame Con trỏ bộ đệm 240*240 phần tử uint16_t nằm trong RAM hỗ trợ DMA (`MALLOC_CAP_DMA`).
 * @return ESP_OK nếu đã đẩy lệnh truyền vào hàng đợi DMA thành công; mã lỗi esp_err_t nếu thất bại.
 */
esp_err_t board_lcd_start_frame(const uint16_t *frame);

/**
 * @brief Chờ cho tới khi lượt truyền SPI DMA trước đó hoàn tất (dựa trên ngắt và semaphore).
 *
 * Trong lúc chờ, task hiện tại nhường CPU cho FreeRTOS (nên task Idle vẫn chạy, tránh watchdog).
 *
 * @return ESP_OK nếu nhận được tín hiệu xong khung trước thời hạn chờ; ESP_ERR_TIMEOUT nếu quá hạn.
 */
esp_err_t board_lcd_wait_frame(void);

/**
 * @brief Gửi trọn một khung hình 240x240 lên màn hình và chờ DMA hoàn tất (chế độ đồng bộ).
 *
 * @param[in] frame Con trỏ bộ đệm 240*240 phần tử uint16_t nằm trong RAM dùng được DMA.
 * @return ESP_OK nếu gửi và chờ xong thành công; mã lỗi esp_err_t nếu lỗi SPI hoặc timeout.
 */
esp_err_t board_lcd_draw_frame(const uint16_t *frame);
