// Bước đầu DSP chỉ cần board: tạo sóng sin số, FFT bằng ESP-DSP, tự kiểm tra đỉnh phổ.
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

#define FFT_SIZE 1024
#define SAMPLE_RATE_HZ 16000.0f
#define BIN_HZ (SAMPLE_RATE_HZ / FFT_SIZE)
#define LED_LEVEL 20

static const char *TAG = "dsp";
static const float TONES_HZ[] = {440.0f, 1000.0f, 3000.0f};
#define TONE_COUNT (sizeof(TONES_HZ) / sizeof(TONES_HZ[0]))

// Trạng thái toàn cục để xem bằng GDB (print g_result, x/16fw s_fft).
typedef struct {
    uint32_t step;
    float tone_hz;
    float peak_hz;
    int peak_bin;
    int64_t fft_us;
    bool pass;
} dsp_result_t;

volatile dsp_result_t g_result;
static float s_window[FFT_SIZE];
static __attribute__((aligned(16))) float s_fft[2 * FFT_SIZE]; // re, im xen kẽ

static void load_sine(float freq_hz)
{
    for (int i = 0; i < FFT_SIZE; i++) {
        const float sample = sinf(2.0f * (float)M_PI * freq_hz * i / SAMPLE_RATE_HZ);
        s_fft[2 * i] = sample * s_window[i];
        s_fft[2 * i + 1] = 0.0f;
    }
}

// Bin có năng lượng lớn nhất ở nửa phổ dương, bỏ qua DC.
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

// Hàm riêng, không inline: chỗ đặt breakpoint ổn định.
static __attribute__((noinline)) void report_result(void)
{
    if (g_result.pass) {
        ESP_LOGI(TAG, "PASS step=%lu sin=%.1fHz peak=%.1fHz bin=%d fft=%lldus", (unsigned long)g_result.step,
                 g_result.tone_hz, g_result.peak_hz, g_result.peak_bin, g_result.fft_us);
    } else {
        ESP_LOGE(TAG, "FAIL step=%lu sin=%.1fHz peak=%.1fHz bin=%d", (unsigned long)g_result.step,
                 g_result.tone_hz, g_result.peak_hz, g_result.peak_bin);
    }
}

void app_main(void)
{
    board_led_init();
    ESP_ERROR_CHECK(dsps_fft2r_init_fc32(NULL, FFT_SIZE));
    dsps_wind_hann_f32(s_window, FFT_SIZE);

    for (uint32_t step = 0;; step++) {
        const size_t tone = step % TONE_COUNT;
        board_led_set(tone == 0 ? LED_LEVEL : 0, tone == 1 ? LED_LEVEL : 0, tone == 2 ? LED_LEVEL : 0);

        load_sine(TONES_HZ[tone]);
        const int64_t start_us = esp_timer_get_time();
        ESP_ERROR_CHECK(dsps_fft2r_fc32(s_fft, FFT_SIZE));
        ESP_ERROR_CHECK(dsps_bit_rev_fc32(s_fft, FFT_SIZE));
        const int64_t elapsed_us = esp_timer_get_time() - start_us;

        const int bin = find_peak_bin();
        g_result.step = step;
        g_result.tone_hz = TONES_HZ[tone];
        g_result.peak_bin = bin;
        g_result.peak_hz = bin * BIN_HZ;
        g_result.fft_us = elapsed_us;
        g_result.pass = fabsf(bin * BIN_HZ - TONES_HZ[tone]) <= BIN_HZ;
        report_result();
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
