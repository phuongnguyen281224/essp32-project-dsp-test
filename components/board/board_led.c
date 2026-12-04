/**
 * @file board_led.c
 * @brief Driver điều khiển 1 LED RGB địa chỉ hóa (WS2812/NeoPixel) tích hợp trên GPIO48.
 *
 * Dùng thành phần `espressif/led_strip` kết hợp ngoại vi RMT (Remote Control Transceiver)
 * để tạo chuỗi xung định thời chuẩn phần cứng mà không cần CPU lặp chờ theo micro-giây.
 */

#include "board_led.h"

#include "esp_err.h"
#include "led_strip.h"

/** Chân GPIO nối với LED RGB tích hợp trên board YD-ESP32-23 (ESP32-S3). */
#define RGB_LED_GPIO 48

/** Handle của dải LED sau khi khởi tạo RMT; giữ static để đóng gói trong file driver. */
static led_strip_handle_t s_led;

/**
 * @brief Khởi tạo LED RGB đơn trên GPIO48 dùng kênh RMT TX.
 *
 * Chọn tần số tick RMT = 10 MHz (100 ns/tick) để phân giải đủ mịn cho xung bit 0/1
 * của LED WS2812. Theo quy ước của dự án, driver này tự kiểm tra lỗi bằng ESP_ERROR_CHECK.
 */
void board_led_init(void)
{
    const led_strip_config_t strip_config = {.strip_gpio_num = RGB_LED_GPIO, .max_leds = 1};
    const led_strip_rmt_config_t rmt_config = {.resolution_hz = 10 * 1000 * 1000};

    /*
     * [Thư viện: led_strip_new_rmt_device] (espressif/led_strip)
     * - Đầu vào: &strip_config (chân GPIO48, tối đa 1 LED), &rmt_config (xung nhịp RMT 10 MHz).
     * - Chức năng: Cấp phát kênh RMT TX, bộ mã hóa bit WS2812 mặc định và cấp vùng nhớ pixel.
     * - Đầu ra: Ghi handle hợp lệ vào &s_led; trả về ESP_OK nếu thành công hoặc mã lỗi esp_err_t.
     *
     * [Macro thư viện: ESP_ERROR_CHECK] (esp_err.h)
     * - Đầu vào: Mã trả về kiểu esp_err_t của lời gọi hàm bên trong.
     * - Chức năng: Kiểm tra kết quả; nếu khác ESP_OK thì in vị trí lỗi ra UART/USB và gọi abort().
     * - Đầu ra: Không trả về giá trị (chỉ đi tiếp khi mã lỗi là ESP_OK).
     */
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &s_led));
}

/**
 * @brief Ghi màu RGB mới cho bóng LED số 0 và phát tín hiệu cập nhật ra chân GPIO48.
 *
 * @param[in] red   Mức sáng kênh Đỏ (0..255).
 * @param[in] green Mức sáng kênh Xanh lá (0..255).
 * @param[in] blue  Mức sáng kênh Xanh dương (0..255).
 */
void board_led_set(uint32_t red, uint32_t green, uint32_t blue)
{
    /*
     * [Thư viện: led_strip_set_pixel] (espressif/led_strip)
     * - Đầu vào: s_led (handle dải LED), index = 0 (bóng đầu tiên), các kênh red, green, blue.
     * - Chức năng: Ghi giá trị màu vào bộ đệm RAM nội bộ của driver (chưa phát xung ra chân GPIO).
     * - Đầu ra: Trả về ESP_OK nếu tham số hợp lệ, hoặc ESP_ERR_INVALID_ARG / ESP_FAIL nếu lỗi.
     */
    ESP_ERROR_CHECK(led_strip_set_pixel(s_led, 0, red, green, blue));

    /*
     * [Thư viện: led_strip_refresh] (espressif/led_strip)
     * - Đầu vào: s_led (handle dải LED đang giữ dữ liệu màu trong RAM).
     * - Chức năng: Kích hoạt phần cứng RMT truyền toàn bộ bộ đệm màu ra chân GPIO và chờ xong.
     * - Đầu ra: Trả về ESP_OK khi truyền hoàn tất (LED đổi màu ngay), hoặc ESP_FAIL nếu lỗi.
     */
    ESP_ERROR_CHECK(led_strip_refresh(s_led));
}
