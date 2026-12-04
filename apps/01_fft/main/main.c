/**
 * @file main.c
 * @brief Bài 01 - Phân tích phổ tần số bằng FFT (Fast Fourier Transform) với ESP-DSP.
 *
 * Chương trình tự tạo sóng sin số trong bộ nhớ (ở các tần số 440, 1000, 3000 Hz),
 * nhân cửa sổ Hann để giảm rò phổ (spectral leakage), chạy FFT phức cơ số 2 bằng ESP-DSP,
 * tìm bin có năng lượng cực đại ở nửa phổ dương rồi đổi ra tần số (Hz) để tự kiểm tra PASS/FAIL.
 * Lưu ý: bài này dùng tín hiệu giả lập trong phần mềm, chưa đọc micro I2S thật.
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "board_led.h"
#include "esp_dsp.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** Số điểm của phép biến đổi FFT (phải là lũy thừa của 2 để dùng thuật toán radix-2). */
#define FFT_SIZE 1024
/** Tần số lấy mẫu giả định (Hz); giới hạn Nyquist tương ứng là 8000 Hz. */
#define SAMPLE_RATE_HZ 16000.0f
/** Độ phân giải tần số mỗi bin = 16000 / 1024 = 15.625 Hz. */
#define BIN_HZ (SAMPLE_RATE_HZ / FFT_SIZE)
/** Độ sáng LED RGB (0..255); đặt thấp để không bị chói mắt khi nhìn trực tiếp. */
#define LED_LEVEL 20

/** Tag nhận diện nguồn log khi in ra console USB/UART. */
static const char *TAG = "dsp";
/** Danh sách 3 tần số sóng sin kiểm thử lần lượt: 440 Hz (lệch bin), 1000 Hz và 3000 Hz (khớp bin). */
static const float TONES_HZ[] = {440.0f, 1000.0f, 3000.0f};
/** Số lượng tần số kiểm thử trong mảng TONES_HZ. */
#define TONE_COUNT (sizeof(TONES_HZ) / sizeof(TONES_HZ[0]))

/**
 * @brief Cấu trúc lưu kết quả đo FFT của bước hiện tại để xem qua log hoặc GDB.
 *
 * Khai báo toàn cục `volatile` để trình biên dịch luôn ghi thật ra RAM, giúp GDB đọc
 * đúng trạng thái mới nhất khi dừng tại breakpoint (xem debug.gdb: `print g_result`).
 */
typedef struct {
    uint32_t step;    /**< Chỉ số bước lặp tăng dần từ 0. */
    float tone_hz;    /**< Tần số sóng sin lý thuyết vừa tạo (Hz). */
    float peak_hz;    /**< Tần số tương ứng với bin đỉnh tìm được = peak_bin * BIN_HZ (Hz). */
    int peak_bin;     /**< Chỉ số bin có năng lượng lớn nhất trong nửa phổ dương. */
    int64_t fft_us;   /**< Thời gian thực thi FFT + đảo bit, tính bằng micro-giây. */
    bool pass;        /**< true nếu |peak_hz - tone_hz| <= 1 độ rộng bin (15.625 Hz). */
} dsp_result_t;

/** Biến toàn cục cho phép GDB theo dõi kết quả kiểm tra ngay tại điểm dừng report_result(). */
volatile dsp_result_t g_result;
/** Bảng hệ số cửa sổ Hann có độ dài FFT_SIZE, chỉ tính 1 lần lúc khởi động. */
static float s_window[FFT_SIZE];
/**
 * Bộ đệm vào/ra cho FFT phức: lưu xen kẽ [Re0, Im0, Re1, Im1, ..., Re(N-1), Im(N-1)].
 * Căn lề 16 byte (`aligned(16)`) để các lệnh SIMD của ESP32-S3 (ESP-DSP) truy cập tối ưu.
 */
static __attribute__((aligned(16))) float s_fft[2 * FFT_SIZE]; // re, im xen kẽ

/**
 * @brief Sinh 1 khung sóng sin thực có tần số `freq_hz`, nhân cửa sổ Hann và nạp vào `s_fft`.
 *
 * Vì tín hiệu đầu vào là số thực thuần túy nên phần thực đặt bằng `sample * s_window[i]`
 * và phần ảo đặt bằng `0.0f`.
 *
 * @param[in] freq_hz Tần số sóng sin cần tạo (Hz).
 */
static void load_sine(float freq_hz)
{
    for (int i = 0; i < FFT_SIZE; i++) {
        /*
         * [Thư viện chuẩn C: sinf] (math.h)
         * - Đầu vào: Góc pha kiểu float tính bằng radian (2*pi * f * n / Fs).
         * - Chức năng: Tính giá trị sin lượng giác độ chính xác đơn (single-precision float).
         * - Đầu ra: Giá trị sin nằm trong đoạn [-1.0f, 1.0f].
         */
        const float sample = sinf(2.0f * (float)M_PI * freq_hz * i / SAMPLE_RATE_HZ);
        s_fft[2 * i] = sample * s_window[i];
        s_fft[2 * i + 1] = 0.0f;
    }
}

/**
 * @brief Tìm chỉ số bin có năng lượng phổ lớn nhất trong nửa phổ dương (bỏ qua bin DC).
 *
 * Do phổ FFT của tín hiệu thực đối xứng qua bin N/2 (Nyquist), ta chỉ cần quét từ
 * bin 1 đến `FFT_SIZE / 2 - 1`. Bỏ bin 0 vì đó là thành phần một chiều (DC).
 * Không lấy căn bậc hai (`sqrtf`) khi so sánh vì hàm căn đơn điệu tăng, giúp tiết kiệm CPU.
 *
 * @return Chỉ số bin `peak` trong khoảng [1 .. FFT_SIZE/2 - 1] có `Re^2 + Im^2` lớn nhất.
 */
static int find_peak_bin(void)
{
    int peak = 1;
    float peak_power = 0.0f;
    for (int i = 1; i < FFT_SIZE / 2; i++) {
        const float power = s_fft[2 * i] * s_fft[2 * i] + s_fft[2 * i + 1] * s_fft[2 * i + 1];
        if (power > peak_power) {
            peak_power = power;
            peak = i;
        }
    }
    return peak;
}

/**
 * @brief In kết quả PASS/FAIL của bước đo hiện tại ra log.
 *
 * Đánh dấu `__attribute__((noinline))` để trình biên dịch không gộp thân hàm vào app_main(),
 * giữ địa chỉ hàm cố định cho breakpoint `thbreak report_result` trong `debug.gdb`.
 */
static __attribute__((noinline)) void report_result(void)
{
    if (g_result.pass) {
        /*
         * [Thư viện ESP-IDF: ESP_LOGI / ESP_LOGE] (esp_log.h)
         * - Đầu vào: TAG (tên module), chuỗi định dạng printf và các tham số tương ứng.
         * - Chức năng: In thông điệp log mức Info (màu xanh) hoặc Error (màu đỏ) kèm timestamp qua console USB/UART.
         * - Đầu ra: Không trả về giá trị (ghi chuỗi ra cổng serial đang cấu hình).
         */
        ESP_LOGI(TAG, "PASS step=%lu sin=%.1fHz peak=%.1fHz bin=%d fft=%lldus", (unsigned long)g_result.step,
                 g_result.tone_hz, g_result.peak_hz, g_result.peak_bin, g_result.fft_us);
    } else {
        ESP_LOGE(TAG, "FAIL step=%lu sin=%.1fHz peak=%.1fHz bin=%d", (unsigned long)g_result.step,
                 g_result.tone_hz, g_result.peak_hz, g_result.peak_bin);
    }
}

/**
 * @brief Điểm vào chính của ứng dụng ESP-IDF (chạy trong task `main` của FreeRTOS).
 *
 * Khởi tạo LED và bảng hệ số FFT/cửa sổ Hann một lần, sau đó lặp vô hạn qua 3 tần số thử nghiệm,
 * đo thời gian chạy FFT, xác định đỉnh phổ, kiểm tra sai số trong phạm vi 1 bin và chờ 1 giây.
 */
void app_main(void)
{
    /*
     * [Component nội bộ: board_led_init] (board_led.h)
     * - Đầu vào: Không có.
     * - Chức năng: Khởi tạo ngoại vi RMT điều khiển LED RGB tích hợp trên GPIO48.
     * - Đầu ra: Không trả về (tự dừng qua ESP_ERROR_CHECK nếu lỗi).
     */
    board_led_init();

    /*
     * [Thư viện ESP-DSP: dsps_fft2r_init_fc32] (dsps_fft2r.h)
     * - Đầu vào: fft_table_buff = NULL (để thư viện tự quản lý/dùng bảng hệ số nội bộ),
     *            table_size = FFT_SIZE (1024, kích thước FFT tối đa sẽ dùng).
     * - Chức năng: Khởi tạo bảng thừa số xoay (twiddle factors sin/cos) và bảng tra cứu đảo bit cho FFT radix-2 float32.
     * - Đầu ra: Trả về ESP_OK nếu thành công, hoặc mã lỗi DSP (vượt CONFIG_DSP_MAX_FFT_SIZE / đã khởi tạo).
     *
     * [Macro ESP-IDF: ESP_ERROR_CHECK] (esp_err.h)
     * - Đầu vào: Mã esp_err_t trả về từ hàm.
     * - Chức năng: Nếu khác ESP_OK thì in thông tin lỗi và gọi abort() dừng chương trình.
     * - Đầu ra: Không trả về giá trị.
     */
    ESP_ERROR_CHECK(dsps_fft2r_init_fc32(NULL, FFT_SIZE));

    /*
     * [Thư viện ESP-DSP: dsps_wind_hann_f32] (dsps_wind_hann.h)
     * - Đầu vào: window = s_window (mảng đích), len = FFT_SIZE (1024).
     * - Chức năng: Tính các hệ số hàm cửa sổ Hann đối xứng trong đoạn [0, 1] theo công thức 0.5*(1 - cos(2*pi*i/(len-1))).
     * - Đầu ra: Ghi đè `len` giá trị float vào mảng `s_window`; hàm trả về void.
     */
    dsps_wind_hann_f32(s_window, FFT_SIZE);

    for (uint32_t step = 0;; step++) {
        const size_t tone = step % TONE_COUNT;

        /*
         * [Component nội bộ: board_led_set] (board_led.h)
         * - Đầu vào: 3 mức sáng R, G, B (0..255); đổi lần lượt Đỏ (440 Hz), Xanh lá (1000 Hz), Xanh dương (3000 Hz).
         * - Chức năng: Gửi dữ liệu màu mới ra LED RGB qua RMT để quan sát trực quan từng bước thử.
         * - Đầu ra: Không trả về giá trị.
         */
        board_led_set(tone == 0 ? LED_LEVEL : 0, tone == 1 ? LED_LEVEL : 0, tone == 2 ? LED_LEVEL : 0);

        load_sine(TONES_HZ[tone]);

        /*
         * [Thư viện ESP-IDF: esp_timer_get_time] (esp_timer.h)
         * - Đầu vào: Không có.
         * - Chức năng: Đọc bộ đếm thời gian độ phân giải cao của hệ thống kể từ lúc khởi động.
         * - Đầu ra: Số micro-giây (int64_t) tính từ lúc boot; lấy hiệu sau - trước để đo thời gian chạy FFT.
         */
        const int64_t start_us = esp_timer_get_time();

        /*
         * [Thư viện ESP-DSP: dsps_fft2r_fc32] (dsps_fft2r.h)
         * - Đầu vào: data = s_fft (mảng 2*FFT_SIZE float phức xen kẽ Re/Im), N = FFT_SIZE (1024, lũy thừa của 2).
         * - Chức năng: Biến đổi FFT phức cơ số 2 tại chỗ (in-place, tự chọn bản tối ưu SIMD cho ESP32-S3 nếu bật).
         *              Lưu ý: mảng kết quả sau bước này đang xếp theo thứ tự đảo bit (bit-reversed order).
         * - Đầu ra: Ghi đè phổ phức vào chính mảng `s_fft`; trả về ESP_OK hoặc mã lỗi độ dài/chưa init.
         */
        ESP_ERROR_CHECK(dsps_fft2r_fc32(s_fft, FFT_SIZE));

        /*
         * [Thư viện ESP-DSP: dsps_bit_rev_fc32] (dsps_fft2r.h)
         * - Đầu vào: data = s_fft (kết quả FFT đang bị xáo chỉ số), N = FFT_SIZE (số phần tử phức).
         * - Chức năng: Hoán đổi vị trí các phần tử theo phép đảo bit chỉ số để đưa các bin về đúng thứ tự 0..N-1.
         * - Đầu ra: Sắp xếp lại `s_fft` tại chỗ theo thứ tự tần số tăng dần; trả về ESP_OK hoặc mã lỗi độ dài.
         */
        ESP_ERROR_CHECK(dsps_bit_rev_fc32(s_fft, FFT_SIZE));

        const int64_t elapsed_us = esp_timer_get_time() - start_us;

        const int bin = find_peak_bin();
        g_result.step = step;
        g_result.tone_hz = TONES_HZ[tone];
        g_result.peak_bin = bin;
        g_result.peak_hz = bin * BIN_HZ;
        g_result.fft_us = elapsed_us;

        /*
         * [Thư viện chuẩn C: fabsf] (math.h)
         * - Đầu vào: Hiệu tần số (float).
         * - Chức năng: Tính giá trị tuyệt đối của số thực float.
         * - Đầu ra: Độ lệch tần số không âm; coi là PASS nếu sai lệch không vượt quá 1 độ rộng bin (15.625 Hz).
         */
        g_result.pass = fabsf(bin * BIN_HZ - TONES_HZ[tone]) <= BIN_HZ;
        report_result();

        /*
         * [Thư viện FreeRTOS: vTaskDelay & pdMS_TO_TICKS] (freertos/task.h)
         * - Đầu vào: Số tick cần ngủ, quy đổi từ 1000 ms bằng macro pdMS_TO_TICKS(1000).
         * - Chức năng: Tạm dừng task hiện tại ít nhất 1 giây tính từ thời điểm gọi để nhường CPU cho hệ thống.
         * - Đầu ra: Không trả về giá trị.
         */
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
