// Đọc nhiệt độ trong chip, so sánh trung bình trượt với Kalman, LED đổi màu theo nhiệt.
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
#include "soc/sens_struct.h"

#define LED_LEVEL 30.0f
#define LED_SPAN_C 4.0f // lệch +-4 độ so với lúc khởi động thì tới màu đỏ / xanh dương
#define SAMPLE_MS 100
#define LOG_EVERY 10
#define CALIB_SAMPLES 64
#define HEAT_PERIOD_MS 30000

#define TSENS_STEP_C 1.0f // driver làm tròn về từng 1 độ, thô hơn một nấc phần cứng (0.4386 độ)
#define QUANT_VAR (TSENS_STEP_C * TSENS_STEP_C / 12.0f)
// Với tỉ lệ này K ổn định gần 0.118, giảm nhiễu trắng ngang trung bình trượt 16 mẫu: so sánh công bằng.
#define Q_OVER_R 0.0157f

#define SIM_SAMPLES 2000
#define SIM_STEP_AT 1000
#define SIM_NOISE_STD 0.5f
#define SIM_STEP_C 5.0f

static const char *TAG = "temp";

// Trạng thái để xem bằng GDB.
typedef struct {
    uint32_t n;
    float raw;
    float avg;
    float kal;
    float baseline;
    bool heating;
} temp_state_t;

volatile temp_state_t g_temp;
moving_avg_t g_avg;
kalman_t g_kalman;

typedef struct {
    float err2;
    int steady_count;
    int rise; // số mẫu để đi được 63% bước nhảy, -1 nếu chưa tới
} sim_score_t;

static float gaussian(void)
{
    const float u1 = (esp_random() + 1.0f) / 4294967296.0f;
    const float u2 = esp_random() / 4294967296.0f;
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * (float)M_PI * u2);
}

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

// Tín hiệu giả lập biết trước giá trị thật, nhờ đó đo được sai số của từng bộ lọc.
static void run_simulation(void)
{
    moving_avg_t avg = {0};
    kalman_t kal;
    const float r = SIM_NOISE_STD * SIM_NOISE_STD;
    kalman_init(&kal, 0.0f, Q_OVER_R * r, r);
    sim_score_t raw_s = {.rise = -1}, avg_s = {.rise = -1}, kal_s = {.rise = -1};

    for (int i = 0; i < SIM_SAMPLES; i++) {
        const float truth = i < SIM_STEP_AT ? 0.0f : SIM_STEP_C;
        const float z = truth + SIM_NOISE_STD * gaussian();
        score_sample(&raw_s, i, z, truth);
        score_sample(&avg_s, i, moving_avg_update(&avg, z), truth);
        score_sample(&kal_s, i, kalman_update(&kal, z), truth);
    }
    const float raw_rmse = sqrtf(raw_s.err2 / raw_s.steady_count);
    const float avg_rmse = sqrtf(avg_s.err2 / avg_s.steady_count);
    const float kal_rmse = sqrtf(kal_s.err2 / kal_s.steady_count);
    const bool pass = avg_rmse < raw_rmse / 2 && kal_rmse < raw_rmse / 2 && avg_s.rise > 0 && kal_s.rise > 0;
    ESP_LOGI(TAG, "SIM %s rmse raw=%.3f avg=%.3f kal=%.3f | rise63 avg=%d kal=%d mau | K=%.3f",
             pass ? "PASS" : "FAIL", raw_rmse, avg_rmse, kal_rmse, avg_s.rise, kal_s.rise, kal.k);
}

static float read_temp(temperature_sensor_handle_t sensor)
{
    float celsius = 0.0f;
    ESP_ERROR_CHECK(temperature_sensor_get_celsius(sensor, &celsius));
    return celsius;
}

// Đo trung bình và phương sai lúc khởi động để chọn R, không nhỏ hơn nhiễu lượng tử hóa.
static void calibrate(temperature_sensor_handle_t sensor)
{
    float mean = 0.0f, m2 = 0.0f;
    for (int i = 1; i <= CALIB_SAMPLES; i++) {
        const float z = read_temp(sensor);
        const float delta = z - mean;
        mean += delta / i;
        m2 += delta * (z - mean);
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    const float var = m2 / (CALIB_SAMPLES - 1);
    const float r = fmaxf(var, QUANT_VAR);
    kalman_init(&g_kalman, mean, Q_OVER_R * r, r);
    g_temp.baseline = mean;
    ESP_LOGI(TAG, "CALIB mean=%.2fC std=%.3fC R=%.4f Q=%.6f", mean, sqrtf(var), r, g_kalman.q);
}

// Bận CPU1 xen kẽ để chip ấm lên rồi nguội đi, cho bộ lọc có thay đổi thật để bám.
static void heater_task(void *arg)
{
    const TickType_t period = pdMS_TO_TICKS(HEAT_PERIOD_MS);
    volatile float sink = 1.0f;
    while (true) {
        g_temp.heating = false;
        vTaskDelay(period);
        g_temp.heating = true;
        const TickType_t start = xTaskGetTickCount();
        while (xTaskGetTickCount() - start < period) {
            sink = sink * 1.0001f + 0.1f;
        }
    }
}

static void show_temp(float celsius)
{
    const float t = fmaxf(-1.0f, fminf(1.0f, (celsius - g_temp.baseline) / LED_SPAN_C));
    const float red = fmaxf(t, 0.0f) * LED_LEVEL;
    const float blue = fmaxf(-t, 0.0f) * LED_LEVEL;
    board_led_set((uint32_t)red, (uint32_t)(LED_LEVEL - red - blue), (uint32_t)blue);
}

// Chỗ đặt breakpoint.
static __attribute__((noinline)) void report(void)
{
    ESP_LOGI(TAG, "n=%lu heat=%d raw=%.2f avg=%.2f kal=%.2f K=%.3f", (unsigned long)g_temp.n, g_temp.heating,
             g_temp.raw, g_temp.avg, g_temp.kal, g_kalman.k);
}

void app_main(void)
{
    board_led_init();

    const temperature_sensor_config_t temp_config = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 80);
    temperature_sensor_handle_t sensor = NULL;
    ESP_ERROR_CHECK(temperature_sensor_install(&temp_config, &sensor));
    ESP_ERROR_CHECK(temperature_sensor_enable(sensor));

    vTaskDelay(pdMS_TO_TICKS(1500)); // chờ máy tính mở lại cổng USB để không mất dòng SIM
    run_simulation();
    calibrate(sensor);
    if (xTaskCreatePinnedToCore(heater_task, "heater", 2048, NULL, 1, NULL, 1) != pdPASS) {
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
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(SAMPLE_MS));
    }
}
