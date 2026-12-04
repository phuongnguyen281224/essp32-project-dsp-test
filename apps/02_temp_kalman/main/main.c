/**
 * @file main.c
 * @brief Bài 02 - Đọc cảm biến nhiệt độ nội chip ESP32-S3, so sánh bộ lọc trung bình trượt và Kalman.
 *
 * Quy trình hoạt động:
 * 1. Chạy mô phỏng (`run_simulation`) trên tín hiệu bước nhảy biết trước đáp án để đo RMSE và tốc độ bám (SIM PASS/FAIL).
 * 2. Hiệu chuẩn tại chỗ (`calibrate`) với 64 mẫu đầu để ước lượng nền nhiệt và phương sai nhiễu đo R.
 * 3. Tạo `heater_task` ghim trên CPU1 làm chip nóng/nguội theo chu kỳ 30 giây để có biến thiên nhiệt thật.
 * 4. Đọc cảm biến đều đặn mỗi 100 ms bằng `vTaskDelayUntil`, cập nhật cả 2 bộ lọc và đổi màu LED theo độ lệch nhiệt.
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "board_led.h"
#include "driver/temperature_sensor.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_random.h"
#include "filters.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
/* Giữ include soc/sens_struct.h để file ELF chứa định nghĩa kiểu SENS cho kịch bản GDB debug.gdb (`print SENS.sar_tctrl`). */
#include "soc/sens_struct.h"

/** Độ sáng tối đa (0..255) cho mỗi kênh của LED RGB. */
#define LED_LEVEL 30.0f
/** Độ lệch nhiệt (+/- độ C) so với mức khởi động để LED chuyển hoàn toàn sang Đỏ hoặc Xanh dương. */
#define LED_SPAN_C 4.0f // lệch +-4 độ so với lúc khởi động thì tới màu đỏ / xanh dương
/** Chu kỳ lấy mẫu nhiệt độ (ms) -> tần số lấy mẫu 10 Hz. */
#define SAMPLE_MS 100
/** Số chu kỳ lấy mẫu giữa 2 lần in log (`10 * 100 ms = 1 giây`). */
#define LOG_EVERY 10
/** Số mẫu thu thập khi khởi động để tính nhiệt độ nền và phương sai nhiễu đo R. */
#define CALIB_SAMPLES 64
/** Chu kỳ bật/tắt tải giả nhiệt trên CPU1 (30 giây làm nóng, 30 giây nghỉ). */
#define HEAT_PERIOD_MS 30000

/** Bước lượng tử hóa 1 °C do API driver trả về (thô hơn nấc phần cứng ~0.4386 °C). */
#define TSENS_STEP_C 1.0f // driver làm tròn về từng 1 độ, thô hơn một nấc phần cứng (0.4386 độ)
/** Phương sai nhiễu lượng tử hóa của phân bố đều độ rộng Delta: Delta^2 / 12 ≈ 0.0833. */
#define QUANT_VAR (TSENS_STEP_C * TSENS_STEP_C / 12.0f)
// Với tỉ lệ này K ổn định gần 0.118, giảm nhiễu trắng ngang trung bình trượt 16 mẫu: so sánh công bằng.
#define Q_OVER_R 0.0157f

/** Tổng số mẫu dùng trong bài tự kiểm tra mô phỏng. */
#define SIM_SAMPLES 2000
/** Chỉ số mẫu tại đó tín hiệu thật nhảy bậc từ 0 lên SIM_STEP_C. */
#define SIM_STEP_AT 1000
/** Độ lệch chuẩn của nhiễu Gauss cộng thêm trong mô phỏng (°C). */
#define SIM_NOISE_STD 0.5f
/** Biên độ bước nhảy nhiệt độ trong mô phỏng (°C). */
#define SIM_STEP_C 5.0f

/** Tag dùng cho hệ thống log ESP-IDF. */
static const char *TAG = "temp";

/**
 * @brief Tập hợp các đại lượng đo và lọc tại thời điểm hiện tại để quan sát bằng GDB (`print g_temp`).
 */
typedef struct {
    uint32_t n;     /**< Số thứ tự mẫu đo thực tế. */
    float raw;      /**< Giá trị nhiệt độ thô mới đọc từ cảm biến (°C). */
    float avg;      /**< Đầu ra của bộ lọc trung bình trượt 16 mẫu (°C). */
    float kal;      /**< Đầu ra của bộ lọc Kalman 1 chiều (°C). */
    float baseline; /**< Nhiệt độ nền trung bình đo được lúc hiệu chuẩn (°C). */
    bool heating;   /**< true khi `heater_task` trên CPU1 đang chạy vòng lặp đốt tải. */
} temp_state_t;

/** Biến trạng thái toàn cục volatile để GDB luôn đọc đúng giá trị mới nhất từ RAM. */
volatile temp_state_t g_temp;
/** Trạng thái bộ lọc trung bình trượt dùng cho dữ liệu cảm biến thật (biến toàn cục để GDB inspect). */
moving_avg_t g_avg;
/** Trạng thái bộ lọc Kalman dùng cho dữ liệu cảm biến thật (biến toàn cục để GDB inspect). */
kalman_t g_kalman;

/**
 * @brief Bộ tích lũy chỉ số đánh giá cho một tín hiệu trong mô phỏng.
 */
typedef struct {
    float err2;       /**< Tổng bình phương sai số ở các vùng ổn định (dùng tính RMSE). */
    int steady_count; /**< Số mẫu nằm trong vùng ổn định đã được cộng dồn. */
    int rise;         /**< Số mẫu kể từ bước nhảy để đầu ra chạm 63% biên độ, -1 nếu chưa đạt. */
} sim_score_t;

/**
 * @brief Sinh một số ngẫu nhiên theo phân bố chuẩn N(0, 1) bằng phép biến đổi Box-Muller.
 *
 * Biến đổi hai biến phân bố đều `u1 in (0, 1]` và `u2 in [0, 1)` thành mẫu Gauss chuẩn
 * có trung bình 0 và độ lệch chuẩn 1. Cộng 1.0f cho `esp_random()` ở `u1` để tránh `logf(0)`.
 *
 * @return Một mẫu ngẫu nhiên phân bố chuẩn tắc N(0, 1).
 */
static float gaussian(void)
{
    /*
     * [Thư viện ESP-IDF: esp_random] (esp_random.h)
     * - Đầu vào: Không có.
     * - Chức năng: Lấy một số nguyên 32-bit ngẫu nhiên từ bộ sinh ngẫu nhiên phần cứng (RNG) của ESP32-S3.
     * - Đầu ra: Giá trị uint32_t trong đoạn [0, UINT32_MAX]; chia cho 2^32 để chuẩn hóa về [0, 1).
     */
    const float u1 = (esp_random() + 1.0f) / 4294967296.0f;
    const float u2 = esp_random() / 4294967296.0f;

    /*
     * [Thư viện chuẩn C: sqrtf, logf, cosf] (math.h)
     * - Đầu vào: u1 in (0, 1] cho logf (log tự nhiên), giá trị không âm cho sqrtf, góc radian cho cosf.
     * - Chức năng: Tính căn bậc hai, logarit cơ số e và cosin dạng float để áp dụng công thức Box-Muller.
     * - Đầu ra: Giá trị float tương ứng kết hợp thành mẫu phân bố chuẩn N(0, 1).
     */
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * (float)M_PI * u2);
}

/**
 * @brief Chấm điểm sai số ổn định và thời gian đáp ứng bước nhảy tại mẫu thứ `i`.
 *
 * Bỏ qua giai đoạn quá độ đầu (0..99) và vùng chuyển tiếp ngay sau bước nhảy (1000..1199)
 * khi tích lũy bình phương sai số để đo đúng mức khử nhiễu ở trạng thái xác lập.
 *
 * @param[in,out] s        Con trỏ tới bộ đếm điểm số của chuỗi đang đánh giá.
 * @param[in]     i        Chỉ số mẫu hiện tại trong mô phỏng (0 .. SIM_SAMPLES-1).
 * @param[in]     estimate Giá trị đầu ra của bộ lọc (hoặc mẫu thô) tại bước `i`.
 * @param[in]     truth    Giá trị thật lý tưởng (không nhiễu) tại bước `i`.
 */
static void score_sample(sim_score_t *s, int i, float estimate, float truth)
{
    const bool is_steady = (i >= 100 && i < SIM_STEP_AT) || i >= SIM_STEP_AT + 200;
    if (is_steady) {
        s->err2 += (estimate - truth) * (estimate - truth);
        s->steady_count++;
    }
    if (i >= SIM_STEP_AT && s->rise < 0 && estimate >= 0.63f * SIM_STEP_C) {
        s->rise = i - SIM_STEP_AT + 1;
    }
}

/**
 * @brief Tự kiểm tra hai bộ lọc bằng tín hiệu bậc thang giả lập biết trước chân lý (`truth`).
 *
 * Trên cảm biến thật không có giá trị nhiệt độ lý tưởng để tính sai số tuyệt đối, nên phải
 * chạy mô phỏng trước để chứng minh cả hai bộ lọc đều giảm RMSE tối thiểu 2 lần so với nhiễu thô
 * và phản ứng được với bước nhảy. In ra log `SIM PASS` hoặc `SIM FAIL`.
 */
static void run_simulation(void)
{
    moving_avg_t avg = {0};
    kalman_t kal;
    const float r = SIM_NOISE_STD * SIM_NOISE_STD;

    /*
     * [Component nội bộ: kalman_init] (filters.h)
     * - Đầu vào: &kal, x0 = 0.0f, q = Q_OVER_R * r, r = phương sai nhiễu giả lập (0.25).
     * - Chức năng: Khởi tạo trạng thái ban đầu cho bộ lọc Kalman dùng trong bài mô phỏng.
     * - Đầu ra: Không trả về giá trị; ghi cấu hình vào struct `kal`.
     */
    kalman_init(&kal, 0.0f, Q_OVER_R * r, r);
    sim_score_t raw_s = {.rise = -1}, avg_s = {.rise = -1}, kal_s = {.rise = -1};

    for (int i = 0; i < SIM_SAMPLES; i++) {
        const float truth = i < SIM_STEP_AT ? 0.0f : SIM_STEP_C;
        const float z = truth + SIM_NOISE_STD * gaussian();
        score_sample(&raw_s, i, z, truth);

        /*
         * [Component nội bộ: moving_avg_update & kalman_update] (filters.h)
         * - Đầu vào: Con trỏ tới struct trạng thái (&avg hoặc &kal) và mẫu đo nhiễu `z`.
         * - Chức năng: Cập nhật trạng thái mỗi bộ lọc theo mẫu mới (FIR 16 mẫu vs Kalman 1D).
         * - Đầu ra: Giá trị ước lượng float đã lọc tại bước thứ `i`.
         */
        score_sample(&avg_s, i, moving_avg_update(&avg, z), truth);
        score_sample(&kal_s, i, kalman_update(&kal, z), truth);
    }
    const float raw_rmse = sqrtf(raw_s.err2 / raw_s.steady_count);
    const float avg_rmse = sqrtf(avg_s.err2 / avg_s.steady_count);
    const float kal_rmse = sqrtf(kal_s.err2 / kal_s.steady_count);
    const bool pass = avg_rmse < raw_rmse / 2 && kal_rmse < raw_rmse / 2 && avg_s.rise > 0 && kal_s.rise > 0;

    /*
     * [Thư viện ESP-IDF: ESP_LOGI] (esp_log.h)
     * - Đầu vào: TAG, chuỗi format và các biến RMSE, thời gian đáp ứng 63%, hệ số K.
     * - Chức năng: In kết quả tự kiểm định mô phỏng ra serial để tools/run.ps1 đối chiếu PASS/FAIL.
     * - Đầu ra: Không trả về giá trị.
     */
    ESP_LOGI(TAG, "SIM %s rmse raw=%.3f avg=%.3f kal=%.3f | rise63 avg=%d kal=%d mau | K=%.3f",
             pass ? "PASS" : "FAIL", raw_rmse, avg_rmse, kal_rmse, avg_s.rise, kal_s.rise, kal.k);
}

/**
 * @brief Đọc một mẫu nhiệt độ tức thời (°C) từ driver cảm biến nội của ESP32-S3.
 *
 * @param[in] sensor Handle cảm biến nhiệt độ đã được install và enable.
 * @return Nhiệt độ đo được tính bằng độ C (float).
 */
static float read_temp(temperature_sensor_handle_t sensor)
{
    float celsius = 0.0f;

    /*
     * [Thư viện ESP-IDF: temperature_sensor_get_celsius] (driver/temperature_sensor.h)
     * - Đầu vào: sensor (handle đã kích hoạt), &celsius (con trỏ nhận kết quả).
     * - Chức năng: Đọc thanh ghi cảm biến nhiệt trong chip (SARADC internal temp) và quy đổi sang độ C.
     *              Lưu ý: không gọi từ ngắt (ISR).
     * - Đầu ra: Ghi nhiệt độ (°C) vào `*out_celsius`; trả về ESP_OK nếu đọc hợp lệ hoặc ESP_FAIL/INVALID_STATE.
     *
     * [Macro ESP-IDF: ESP_ERROR_CHECK] (esp_err.h)
     * - Đầu vào: Mã esp_err_t của hàm bên trong.
     * - Chức năng: Dừng chương trình (`abort()`) và in báo lỗi nếu kết quả khác ESP_OK.
     * - Đầu ra: Không trả về giá trị.
     */
    ESP_ERROR_CHECK(temperature_sensor_get_celsius(sensor, &celsius));
    return celsius;
}

/**
 * @brief Đo `CALIB_SAMPLES` mẫu lúc khởi động để tính nhiệt độ nền và phương sai nhiễu đo `R`.
 *
 * Áp dụng thuật toán Welford (tính trung bình `mean` và tổng bình phương độ lệch `m2` trực tuyến
 * trong một lần duyệt để tránh sai số mất độ chính xác). Chặn dưới phương sai bởi `QUANT_VAR`
 * vì driver làm tròn từng 1 °C nên phương sai đo không thể nhỏ hơn nhiễu lượng tử hóa Delta^2/12.
 *
 * @param[in] sensor Handle cảm biến nhiệt độ đã bật.
 */
static void calibrate(temperature_sensor_handle_t sensor)
{
    float mean = 0.0f, m2 = 0.0f;
    for (int i = 1; i <= CALIB_SAMPLES; i++) {
        const float z = read_temp(sensor);
        const float delta = z - mean;
        mean += delta / i;
        m2 += delta * (z - mean);

        /*
         * [Thư viện FreeRTOS: vTaskDelay & pdMS_TO_TICKS] (freertos/task.h)
         * - Đầu vào: Số tick tương ứng 20 ms.
         * - Chức năng: Chờ 20 ms giữa các lần đọc mẫu hiệu chuẩn để phần cứng kịp cập nhật và nhường CPU.
         * - Đầu ra: Không trả về giá trị.
         */
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    const float var = m2 / (CALIB_SAMPLES - 1);

    /*
     * [Thư viện chuẩn C: fmaxf] (math.h)
     * - Đầu vào: Hai số float `var` (phương sai thực đo) và `QUANT_VAR` (sàn lượng tử hóa ~0.0833).
     * - Chức năng: Chọn giá trị lớn hơn trong 2 số float (tránh R = 0 khi các mẫu đọc giống hệt nhau).
     * - Đầu ra: Phương sai nhiễu đo `r >= QUANT_VAR`.
     */
    const float r = fmaxf(var, QUANT_VAR);
    kalman_init(&g_kalman, mean, Q_OVER_R * r, r);
    g_temp.baseline = mean;
    ESP_LOGI(TAG, "CALIB mean=%.2fC std=%.3fC R=%.4f Q=%.6f", mean, sqrtf(var), r, g_kalman.q);
}

/**
 * @brief Task chạy trên CPU1 tạo chu kỳ đốt nóng (30s) và nghỉ (30s) để sinh biến thiên nhiệt thật.
 *
 * Dùng biến `volatile float sink` để trình biên dịch không tối ưu hóa bỏ mất vòng lặp tính toán.
 * Dự án tắt watchdog task Idle trên CPU1 trong `sdkconfig.defaults` vì vòng lặp bận này cố ý chiếm trọn CPU1.
 *
 * @param[in] arg Con trỏ tham số truyền khi tạo task (không dùng, truyền NULL).
 */
static void heater_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(HEAT_PERIOD_MS);
    volatile float sink = 1.0f;
    while (true) {
        g_temp.heating = false;
        vTaskDelay(period);
        g_temp.heating = true;

        /*
         * [Thư viện FreeRTOS: xTaskGetTickCount] (freertos/task.h)
         * - Đầu vào: Không có.
         * - Chức năng: Đọc bộ đếm số tick RTOS đã trôi qua kể từ lúc scheduler khởi chạy.
         * - Đầu ra: Giá trị TickType_t hiện tại dùng làm mốc đo khoảng thời gian đốt nóng 30 giây.
         */
        const TickType_t start = xTaskGetTickCount();
        while (xTaskGetTickCount() - start < period) {
            sink = sink * 1.0001f + 0.1f;
        }
    }
}

/**
 * @brief Quy đổi nhiệt độ đã lọc thành màu trên LED RGB so với nhiệt độ nền lúc khởi động.
 *
 * Mức nhiệt bằng `baseline` -> Xanh lá; nóng hơn -> pha dần sang Đỏ; nguội hơn -> pha dần sang Xanh dương.
 * Tổng cường độ 3 kênh luôn giữ bằng `LED_LEVEL`.
 *
 * @param[in] celsius Nhiệt độ hiện tại cần hiển thị (°C).
 */
static void show_temp(float celsius)
{
    /*
     * [Thư viện chuẩn C: fminf & fmaxf] (math.h)
     * - Đầu vào: Giá trị độ lệch chuẩn hóa và cận [-1.0f, 1.0f].
     * - Chức năng: Kẹp (clamp) độ lệch chuẩn hóa `t` vào đoạn [-1, 1] và tách phần dương/âm sang kênh Đỏ/Xanh dương.
     * - Đầu ra: Giá trị `t` nằm gọn trong [-1.0f, 1.0f].
     */
    const float t = fmaxf(-1.0f, fminf(1.0f, (celsius - g_temp.baseline) / LED_SPAN_C));
    const float red = fmaxf(t, 0.0f) * LED_LEVEL;
    const float blue = fmaxf(-t, 0.0f) * LED_LEVEL;

    /*
     * [Component nội bộ: board_led_set] (board_led.h)
     * - Đầu vào: Cường độ R, G, B ép kiểu uint32_t.
     * - Chức năng: Đẩy màu tương ứng với độ lệch nhiệt lên LED RGB GPIO48.
     * - Đầu ra: Không trả về giá trị.
     */
    board_led_set((uint32_t)red, (uint32_t)(LED_LEVEL - red - blue), (uint32_t)blue);
}

/**
 * @brief In bản ghi trạng thái đo và lọc mỗi giây 1 lần; đặt `noinline` làm điểm dừng cố định cho GDB.
 */
static __attribute__((noinline)) void report(void)
{
    ESP_LOGI(TAG, "n=%lu heat=%d raw=%.2f avg=%.2f kal=%.2f K=%.3f", (unsigned long)g_temp.n, g_temp.heating,
             g_temp.raw, g_temp.avg, g_temp.kal, g_kalman.k);
}

/**
 * @brief Điểm vào chính của bài 02: khởi tạo phần cứng, chạy mô phỏng, hiệu chuẩn và vòng lặp lọc 10 Hz.
 */
void app_main(void)
{
    /*
     * [Component nội bộ: board_led_init] (board_led.h)
     * - Đầu vào: Không có.
     * - Chức năng: Khởi tạo LED RGB tích hợp trên board để hiển thị trạng thái nhiệt.
     * - Đầu ra: Không trả về giá trị.
     */
    board_led_init();

    /*
     * [Macro thư viện ESP-IDF: TEMPERATURE_SENSOR_CONFIG_DEFAULT] (driver/temperature_sensor.h)
     * - Đầu vào: Khoảng đo dự kiến min = 20 °C, max = 80 °C (quyết định hệ số DAC/dải đo tối ưu trong chip).
     * - Chức năng: Điền các trường mặc định cho struct `temperature_sensor_config_t` (nguồn xung mặc định, không tắt nguồn).
     * - Đầu ra: Bộ khởi tạo struct cấu hình hợp lệ cho cảm biến nhiệt độ.
     */
    const temperature_sensor_config_t temp_config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 80);
    temperature_sensor_handle_t sensor = NULL;

    /*
     * [Thư viện ESP-IDF: temperature_sensor_install] (driver/temperature_sensor.h)
     * - Đầu vào: &temp_config (dải nhiệt độ 20..80 °C), &sensor (con trỏ nhận handle).
     * - Chức năng: Cấp phát tài nguyên driver và cấu hình phần cứng cảm biến nhiệt nội bộ theo dải đo đã chọn.
     * - Đầu ra: Ghi handle quản lý vào `sensor`; trả về ESP_OK nếu thành công.
     */
    ESP_ERROR_CHECK(temperature_sensor_install(&temp_config, &sensor));

    /*
     * [Thư viện ESP-IDF: temperature_sensor_enable] (driver/temperature_sensor.h)
     * - Đầu vào: sensor (handle đã cài đặt).
     * - Chức năng: Cấp nguồn và kích hoạt mạch đo cảm biến nhiệt trong chip trước khi bắt đầu đọc.
     * - Đầu ra: Trả về ESP_OK nếu bật thành công, hoặc ESP_ERR_INVALID_STATE nếu đã bật trước đó.
     */
    ESP_ERROR_CHECK(temperature_sensor_enable(sensor));

    vTaskDelay(pdMS_TO_TICKS(1500)); // chờ máy tính mở lại cổng USB để không mất dòng SIM
    run_simulation();
    calibrate(sensor);

    /*
     * [Thư viện FreeRTOS/ESP-IDF: xTaskCreatePinnedToCore] (freertos/idf_additions.h)
     * - Đầu vào: heater_task (hàm task), "heater" (tên), 2048 (kích thước stack tính bằng BYTE trong ESP-IDF),
     *            NULL (tham số), 1 (độ ưu tiên thấp), NULL (không cần lấy TaskHandle), 1 (ghim chạy trên Core 1).
     * - Chức năng: Tạo một task FreeRTOS mới chạy song song và ghim cố định lên CPU1 để tạo nhiệt mà không làm gián đoạn Core 0.
     * - Đầu ra: Trả về pdPASS nếu tạo thành công; khác pdPASS (như errCOULD_NOT_ALLOCATE_REQUIRED_MEMORY) nếu thiếu RAM.
     */
    if (xTaskCreatePinnedToCore(heater_task, "heater", 2048, NULL, 1, NULL, 1) != pdPASS) {
        /*
         * [Thư viện ESP-IDF / chuẩn C: ESP_LOGE & abort]
         * - Đầu vào: TAG và thông báo lỗi khi thiếu RAM tạo task.
         * - Chức năng: Log lỗi nghiêm trọng rồi gọi abort() dừng toàn bộ hệ thống ngay lập tức.
         * - Đầu ra: Hàm abort() không bao giờ trả về.
         */
        ESP_LOGE(TAG, "khong tao duoc heater_task");
        abort();
    }

    TickType_t wake = xTaskGetTickCount();
    for (uint32_t n = 0;; n++) {
        const float z = read_temp(sensor);
        g_temp.n = n;
        g_temp.raw = z;
        g_temp.avg = moving_avg_update(&g_avg, z);
        g_temp.kal = kalman_update(&g_kalman, z);
        show_temp(g_temp.kal);
        if (n % LOG_EVERY == 0) {
            report();
        }

        /*
         * [Thư viện FreeRTOS: vTaskDelayUntil] (freertos/task.h)
         * - Đầu vào: &wake (mốc thời gian đánh thức trước đó, sẽ được tự động cộng thêm),
         *            pdMS_TO_TICKS(SAMPLE_MS) (chu kỳ cố định 100 ms).
         * - Chức năng: Ngủ tới đúng mốc `wake + 100 ms` để đảm bảo chu kỳ lấy mẫu đều đặn 10 Hz
         *              (không bị trôi nhịp bởi thời gian xử lý code bên trong vòng lặp như vTaskDelay).
         * - Đầu ra: Tự cập nhật `*pxPreviousWakeTime` (`wake`) cho chu kỳ kế tiếp; trả về void.
         */
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(SAMPLE_MS));
    }
}
