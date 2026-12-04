/**
 * @file main.c
 * @brief Bài 04 - Hoạt hình chú mèo 2 bộ đệm (Double Buffering) song song giữa CPU và SPI DMA.
 *
 * Kỹ thuật cốt lõi (giống mẫu ping-pong buffer trong xử lý tín hiệu thời gian thực):
 * Cấp phát 2 bộ đệm khung `frames[0]` và `frames[1]` trong DMA RAM. Trong lúc phần cứng
 * SPI DMA đang truyền khung vừa vẽ xong, CPU tận dụng ngay khoảng ~46 ms đó để tính và vẽ
 * khung tiếp theo vào bộ đệm còn lại, tăng tốc độ từ ~12 FPS lên ~21 FPS.
 */

#include <inttypes.h>
#include <stdint.h>

#include "board_lcd.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sticker.h"

/** Thời gian chờ cổng USB ổn định lúc mới khởi động (ms). */
#define USB_READY_MS 1500
/** Số khung hình giữa mỗi lần tính tốc độ FPS trung bình và in báo cáo. */
#define REPORT_FRAMES 60
/** Ngưỡng FPS tối thiểu để đạt PASS (kiểm chứng cơ chế vẽ + DMA chạy song song hiệu quả). */
#define MIN_FPS 15

/** Tag log cho ESP-IDF. */
static const char *TAG = "sticker";
/** Thời gian CPU vẽ xong 1 khung (us), đặt toàn cục để kiểm tra bằng GDB. */
int64_t g_render_us;
/** Tốc độ khung hình trung bình đo trên mỗi REPORT_FRAMES khung (FPS). */
int32_t g_fps;

/**
 * @brief In log PASS/FAIL dựa trên tốc độ khung hình `g_fps`; giữ `noinline` làm điểm dừng GDB.
 */
static __attribute__((noinline)) void report_result(void)
{
    if (g_fps >= MIN_FPS) {
        /*
         * [Thư viện ESP-IDF: ESP_LOGI / ESP_LOGE] (esp_log.h)
         * - Đầu vào: TAG, chuỗi định dạng dùng PRId32/PRId64 cho int32_t/int64_t, g_fps và g_render_us.
         * - Chức năng: Xuất thông số hiệu năng vẽ và truyền khung hình ra console serial.
         * - Đầu ra: Không trả về giá trị.
         */
        ESP_LOGI(TAG, "PASS: %" PRId32 " khung/giây, vẽ một khung %" PRId64 " us", g_fps, g_render_us);
    } else {
        ESP_LOGE(TAG, "FAIL: chỉ %" PRId32 " khung/giây, vẽ một khung %" PRId64 " us", g_fps, g_render_us);
    }
}

/**
 * @brief Điểm vào chính: cấp phát 2 framebuffer DMA, chạy vòng lặp vẽ-gửi gối đầu (pipeline).
 */
void app_main(void)
{
    /*
     * [Thư viện FreeRTOS: vTaskDelay & pdMS_TO_TICKS] (freertos/task.h)
     * - Đầu vào: Số tick quy đổi từ 1500 ms.
     * - Chức năng: Chờ máy tính mở lại cổng COM sau khi reset/flash để không lỡ dòng log đầu.
     * - Đầu ra: Không trả về giá trị.
     */
    vTaskDelay(pdMS_TO_TICKS(USB_READY_MS));

    uint16_t *frames[2]; // vẽ khung này trong lúc DMA gửi khung kia
    for (int i = 0; i < 2; i++) {
        /*
         * [Thư viện ESP-IDF: heap_caps_malloc] (esp_heap_caps.h)
         * - Đầu vào: 240*240*2 = 115.200 byte cho mỗi bộ đệm (tổng 230.400 byte cho 2 bộ đệm),
         *            cờ MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL (bắt buộc nằm trong SRAM nội hỗ trợ DMA).
         * - Chức năng: Cấp phát vùng nhớ ping-pong để DMA đọc trực tiếp không cần sao chép trung gian.
         * - Đầu ra: Con trỏ vùng nhớ hợp lệ, hoặc NULL nếu hết DMA SRAM nội.
         */
        frames[i] = heap_caps_malloc(BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * sizeof(uint16_t), MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
        if (!frames[i]) {
            ESP_LOGE(TAG, "FAIL: không đủ RAM cho khung hình");
            return;
        }
    }

    /*
     * [Component nội bộ: board_lcd_init & Macro ESP_ERROR_CHECK]
     * - Đầu vào: Không có đối số cho board_lcd_init(); mã trả về esp_err_t đưa vào ESP_ERROR_CHECK.
     * - Chức năng: Khởi tạo SPI2 DMA, màn hình ST7789 và đèn nền; dừng chip ngay nếu thất bại.
     * - Đầu ra: Trả về ESP_OK khi sẵn sàng nhận lệnh vẽ khung.
     */
    ESP_ERROR_CHECK(board_lcd_init());

    /*
     * [Thư viện ESP-IDF: esp_timer_get_time] (esp_timer.h)
     * - Đầu vào: Không có.
     * - Chức năng: Đọc bộ đếm thời gian hệ thống chính xác tới micro-giây.
     * - Đầu ra: Số micro-giây (int64_t) kể từ lúc boot; dùng để đo thời gian vẽ CPU và tính FPS.
     */
    int64_t mark = esp_timer_get_time();
    for (uint32_t count = 1;; count++) {
        const int64_t start = esp_timer_get_time();
        uint16_t *frame = frames[count % 2];

        /*
         * [Module nội bộ: sticker_render] (sticker.h)
         * - Đầu vào: frame (bộ đệm đích 240x240 RGB565 hiện không bị DMA đụng tới),
         *            seconds (thời gian trôi qua đổi từ us -> ms -> giây để hoạt hình mượt theo thời gian thực).
         * - Chức năng: Vẽ toàn bộ nền gradient, tim bay và chú mèo tại thời điểm `seconds` vào `frame`.
         * - Đầu ra: Cập nhật đủ 57.600 điểm ảnh vào bộ đệm `frame`; trả về void.
         */
        sticker_render(frame, (float)(start / 1000) / 1000.0f);
        g_render_us = esp_timer_get_time() - start;

        /*
         * Trình tự gối đầu:
         * - Lần count=1: chưa có khung nào đang gửi nên bỏ qua wait, gửi ngay frames[1].
         * - Lần count=2: CPU vừa vẽ xong frames[0] TRONG KHI DMA đang gửi frames[1];
         *                chỉ chờ DMA gửi xong frames[1] ngay trước khi phát lệnh gửi frames[0].
         */
        if (count > 1) {
            /*
             * [Component nội bộ: board_lcd_wait_frame] (board_lcd.h)
             * - Đầu vào: Không có.
             * - Chức năng: Ngủ chờ semaphore báo lượt truyền DMA của khung trước đó đã hoàn tất,
             *              giúp task Idle có thời gian chạy và đảm bảo bộ đệm kia an toàn để vẽ lại ở vòng sau.
             * - Đầu ra: Trả về ESP_OK khi xong hoặc ESP_ERR_TIMEOUT nếu quá 500 ms.
             */
            ESP_ERROR_CHECK(board_lcd_wait_frame()); // chờ DMA nên tác vụ idle vẫn được chạy
        }

        /*
         * [Component nội bộ: board_lcd_start_frame] (board_lcd.h)
         * - Đầu vào: frame (bộ đệm 240x240 vừa vẽ xong).
         * - Chức năng: Đẩy yêu cầu truyền SPI DMA vào hàng đợi và trả về ngay để vòng lặp tiếp theo vẽ khung kia.
         * - Đầu ra: Trả về ESP_OK nếu xếp hàng đợi thành công.
         */
        ESP_ERROR_CHECK(board_lcd_start_frame(frame));

        if (count % REPORT_FRAMES == 0) {
            const int64_t now = esp_timer_get_time();
            g_fps = (int32_t)(REPORT_FRAMES * 1000000LL / (now - mark));
            mark = now;
            report_result();
        }
    }
}
