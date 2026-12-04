/**
 * @file board_led.h
 * @brief Giao diện điều khiển LED RGB tích hợp trên board ESP32-S3.
 *
 * Lớp trừu tượng phần cứng (HAL nhỏ) giúp các app bật/đổi màu LED trạng thái
 * mà không cần biết LED nối vào chân GPIO nào hay dùng ngoại vi RMT bên dưới.
 */
#pragma once

#include <stdint.h>

/**
 * @brief Khởi tạo driver cho LED RGB tích hợp trên board.
 *
 * Phải được gọi đúng một lần trước khi gọi board_led_set(). Nếu cấu hình phần cứng
 * thất bại, hàm sẽ tự dừng chương trình qua ESP_ERROR_CHECK bên trong driver.
 */
void board_led_init(void);

/**
 * @brief Đặt màu RGB cho LED tích hợp và đẩy dữ liệu ra đèn ngay lập tức.
 *
 * @param[in] red   Cường độ kênh Đỏ (0..255 với LED RGB 8-bit/kênh).
 * @param[in] green Cường độ kênh Xanh lá (0..255).
 * @param[in] blue  Cường độ kênh Xanh dương (0..255).
 */
void board_led_set(uint32_t red, uint32_t green, uint32_t blue);
