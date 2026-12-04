/**
 * @file main.c
 * @brief Bài 03 - Kiểm tra hiển thị màn hình IPS ST7789 240x240 qua SPI + DMA.
 *
 * Chương trình lần lượt tô toàn màn hình màu Đỏ, Xanh lá, Xanh dương, rồi vẽ mẫu kiểm thử
 * (viền trắng 1 pixel, 3 ô vuông ở 3 góc để nhận biết hướng xoay/gương, và 8 cột màu chuẩn),
 * đồng thời đo thời gian truyền SPI DMA của mỗi khung hình để tự kiểm tra PASS/FAIL.
 * Lưu ý: PASS chỉ chứng minh SPI DMA gửi đủ dữ liệu đúng khoảng thời gian kỳ vọng;
 * màu sắc và bố cục hiển thị đúng hay không cần quan sát trực tiếp bằng mắt.
 */

#include <inttypes.h>
#include <stdint.h>

#include "board_lcd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** Tổng số điểm ảnh trên một khung hình (240 * 240 = 57.600 pixel). */
#define FRAME_PIXELS (BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT)
/** Số dải màu dọc ở phần giữa màn hình mẫu kiểm thử. */
#define BAR_COUNT 8
/** Kích thước cạnh (pixel) của các ô vuông đánh dấu góc và vùng dải đen trên/dưới. */
#define CORNER_SIZE 40
/** Thời gian giữ mỗi màu đơn sắc Đỏ/Xanh lá/Xanh dương trên màn hình (ms). */
#define COLOR_HOLD_MS 1500
/** Thời gian giữ ảnh mẫu kiểm thử trên màn hình (ms). */
#define PATTERN_HOLD_MS 6000
/** Thời gian chờ cổng USB Serial/JTAG kết nối lại sau khi nạp để không hụt log đầu. */
#define USB_READY_MS 1500
/**
 * Ngưỡng thời gian truyền SPI hợp lệ cho 1 khung 115.200 byte ở 20 MHz (micro-giây).
 * Lý thuyết: 115.200 * 8 / 20.000.000 = 46,08 ms. Nhanh hơn 46 ms là thiếu dữ liệu;
 * chậm hơn 60 ms nghĩa là bus SPI hoặc DMA bị nghẽn.
 */
#define FRAME_MIN_US 46000
#define FRAME_MAX_US 60000

/** Tag dùng cho log ESP-IDF. */
static const char *TAG = "lcd";
/** Thời gian truyền khung gần nhất (us), để biến toàn cục cho GDB đọc khi dừng tại report_result(). */
int64_t g_frame_us;
/** Con trỏ tới bộ đệm khung hình (framebuffer) nằm trong RAM nội hỗ trợ DMA. */
static uint16_t *s_frame;

/**
 * @brief Tô toàn bộ bộ đệm `s_frame` bằng một giá trị màu RGB565 đã đảo byte.
 *
 * @param[in] color Màu 16-bit định dạng big-endian RGB565 (tạo từ board_lcd_rgb()).
 */
static void fill(uint16_t color)
{
    for (int i = 0; i < FRAME_PIXELS; i++) {
        s_frame[i] = color;
    }
}

/**
 * @brief Tính màu RGB565 cho điểm ảnh tại tọa độ `(x, y)` của ảnh mẫu kiểm thử.
 *
 * Bố cục ảnh mẫu:
 * - Viền trắng dày 1 pixel quanh 4 cạnh để kiểm tra màn hình có bị cắt mép hay lệch offset không.
 * - Góc trên-trái: Đỏ; góc trên-phải: Xanh lá; góc dưới-trái: Xanh dương (kiểm tra hướng quét/lật trục).
 * - Phần dải trên/dưới còn lại: Đen; phần giữa: 8 cột màu SMPTE cơ bản.
 *
 * @param[in] x Hoành độ điểm ảnh (0 .. BOARD_LCD_WIDTH - 1).
 * @param[in] y Tung độ điểm ảnh (0 .. BOARD_LCD_HEIGHT - 1).
 * @return Giá trị màu RGB565 đã đảo byte cho tọa độ `(x, y)`.
 */
static uint16_t pattern_pixel(int x, int y)
{
    /*
     * [Component nội bộ: board_lcd_rgb] (board_lcd.h)
     * - Đầu vào: 3 kênh màu 8-bit red, green, blue (0..255).
     * - Chức năng: Nén sang RGB565 (5-6-5 bit) và đảo 2 byte (big-endian) đúng thứ tự ST7789 nhận qua SPI.
     * - Đầu ra: Giá trị uint16_t sẵn sàng ghi thẳng vào framebuffer DMA.
     */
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

/**
 * @brief Vẽ toàn bộ ảnh mẫu kiểm thử vào bộ đệm `s_frame` theo từng hàng từ trên xuống dưới.
 */
static void draw_pattern(void)
{
    for (int y = 0; y < BOARD_LCD_HEIGHT; y++) {
        for (int x = 0; x < BOARD_LCD_WIDTH; x++) {
            s_frame[y * BOARD_LCD_WIDTH + x] = pattern_pixel(x, y);
        }
    }
}

/**
 * @brief Kiểm tra thời gian truyền SPI của khung gần nhất và in PASS/FAIL; giữ `noinline` cho GDB.
 */
static __attribute__((noinline)) void report_result(void)
{
    if (g_frame_us >= FRAME_MIN_US && g_frame_us <= FRAME_MAX_US) {
        /*
         * [Thư viện ESP-IDF: ESP_LOGI / ESP_LOGE] (esp_log.h)
         * - Đầu vào: TAG, chuỗi định dạng kèm macro PRId64 (in int64_t chuẩn C99) và giá trị `g_frame_us`.
         * - Chức năng: In thông báo kết quả kiểm tra tốc độ truyền SPI ra cổng serial.
         * - Đầu ra: Không trả về giá trị.
         */
        ESP_LOGI(TAG, "PASS: SPI gửi xong một khung trong %" PRId64 " us (không xác nhận được hình trên màn)", g_frame_us);
    } else {
        ESP_LOGE(TAG, "FAIL: một khung mất %" PRId64 " us", g_frame_us);
    }
}

/**
 * @brief Gửi bộ đệm `s_frame` lên màn hình, đo thời gian gửi và giữ hình trong `hold_ms` ms.
 *
 * @param[in] hold_ms Thời gian tạm dừng sau khi truyền xong để mắt kịp quan sát (mili-giây).
 */
static void show(int hold_ms)
{
    /*
     * [Thư viện ESP-IDF: esp_timer_get_time] (esp_timer.h)
     * - Đầu vào: Không có.
     * - Chức năng: Lấy mốc thời gian hiện tại tính bằng micro-giây kể từ lúc khởi động.
     * - Đầu ra: Giá trị int64_t (us) dùng để tính thời lượng truyền 1 khung SPI DMA.
     */
    const int64_t start = esp_timer_get_time();

    /*
     * [Component nội bộ: board_lcd_draw_frame] (board_lcd.h)
     * - Đầu vào: s_frame (con trỏ vùng nhớ 240x240 RGB565 trong DMA RAM).
     * - Chức năng: Phát lệnh truyền cả khung qua SPI2 DMA và block task chờ semaphore xong khung.
     * - Đầu ra: Trả về ESP_OK khi DMA truyền xong hoàn toàn, hoặc mã lỗi esp_err_t nếu SPI/timeout lỗi.
     *
     * [Macro ESP-IDF: ESP_ERROR_CHECK] (esp_err.h)
     * - Đầu vào: Mã trả về esp_err_t.
     * - Chức năng: Nếu khác ESP_OK thì báo lỗi và abort().
     * - Đầu ra: Không trả về giá trị.
     */
    ESP_ERROR_CHECK(board_lcd_draw_frame(s_frame));
    g_frame_us = esp_timer_get_time() - start;

    /*
     * [Thư viện FreeRTOS: vTaskDelay & pdMS_TO_TICKS] (freertos/task.h)
     * - Đầu vào: Số tick RTOS quy đổi từ `hold_ms`.
     * - Chức năng: Ngủ chờ `hold_ms` ms để người dùng kịp xem màu/ảnh trên màn hình.
     * - Đầu ra: Không trả về giá trị.
     */
    vTaskDelay(pdMS_TO_TICKS(hold_ms));
}

/**
 * @brief Điểm vào chính của bài 03: cấp phát DMA RAM cho 1 khung hình, khởi tạo LCD và lặp trình diễn.
 */
void app_main(void)
{
    vTaskDelay(pdMS_TO_TICKS(USB_READY_MS));

    /*
     * [Thư viện ESP-IDF: heap_caps_malloc] (esp_heap_caps.h)
     * - Đầu vào: size = 240*240*2 (115.200 byte),
     *            caps = MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL (bắt buộc là SRAM nội truy cập được bởi DMA,
     *            tránh cấp vào PSRAM ngoài vốn chậm hơn khi DMA truyền SPI).
     * - Chức năng: Cấp phát khối bộ nhớ đáp ứng đúng yêu cầu phần cứng DMA của SPI2.
     * - Đầu ra: Con trỏ void* tới vùng nhớ đã cấp phát, hoặc NULL nếu không đủ DMA RAM nội.
     */
    s_frame = heap_caps_malloc(FRAME_PIXELS * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    if (!s_frame) {
        ESP_LOGE(TAG, "FAIL: không đủ RAM cho khung hình");
        return;
    }

    /*
     * [Component nội bộ: board_lcd_init] (board_lcd.h)
     * - Đầu vào: Không có.
     * - Chức năng: Khởi tạo semaphore, GPIO đèn nền, bus SPI2 + DMA, panel ST7789 và bật hiển thị.
     * - Đầu ra: Trả về ESP_OK nếu thành công; khác ESP_OK sẽ bị ESP_ERROR_CHECK dừng ngay.
     */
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
