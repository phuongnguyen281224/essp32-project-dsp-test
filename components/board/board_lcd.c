/**
 * @file board_lcd.c
 * @brief Driver màn hình LCD IPS ST7789 240x240 dùng SPI2 + DMA và FreeRTOS binary semaphore.
 *
 * Toàn bộ chân GPIO kết nối với màn hình được tập trung tại đầu file này theo quy ước kiến trúc.
 * Quá trình truyền khung hình sử dụng DMA kết hợp callback ngắt (ISR) để giải phóng CPU trong lúc chờ.
 */

#include "board_lcd.h"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_st7789.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

/** Chân xung nhịp SPI (SCL) nối tới ST7789. */
#define LCD_SCL_GPIO 17
/** Chân dữ liệu SPI MOSI (SDA) từ ESP32-S3 sang ST7789. */
#define LCD_SDA_GPIO 16
/** Chân Reset cứng (RES) của màn hình. */
#define LCD_RES_GPIO 15
/** Chân chọn Lệnh/Dữ liệu (DC: mức 0 = lệnh, mức 1 = tham số/pixel). */
#define LCD_DC_GPIO 7
/**
 * Chân điều khiển đèn nền (BLK).
 * Lưu ý phần cứng thực tế (CLAUDE.md): chân BLK trên module hiện đang nối 3V3 nên luôn sáng,
 * nhưng driver vẫn cấu hình điều khiển GPIO6 để đồng bộ nếu chuyển dây sang GPIO6.
 */
#define LCD_BLK_GPIO 6
/** Bộ điều khiển SPI dùng cho LCD (SPI0/SPI1 dành cho Flash/PSRAM, ứng dụng dùng SPI2_HOST). */
#define LCD_SPI_HOST SPI2_HOST
/** Tần số xung SPI = 20 MHz (1 khung 115.200 byte lý thuyết mất ~46,1 ms). */
#define LCD_CLOCK_HZ (20 * 1000 * 1000)
/** Thời gian chờ tối đa (ms) cho mỗi khung hình DMA trước khi coi là treo/timeout. */
#define FRAME_TIMEOUT_MS 500

/** Tag log dùng cho các macro ESP_RETURN_ON_* trong module này. */
static const char *TAG = "board_lcd";
/** Handle điều khiển panel ST7789 cấp phát bởi esp_lcd_new_panel_st7789(). */
static esp_lcd_panel_handle_t s_panel;
/** Semaphore nhị phân báo hiệu DMA vừa truyền xong toàn bộ màu của một khung hình. */
static SemaphoreHandle_t s_frame_done;

/**
 * @brief Hàm callback chạy trong ngữ cảnh ngắt (ISR) khi SPI DMA gửi xong dữ liệu màu.
 *
 * Chỉ làm đúng một việc nhanh nhất trong ISR: nhả semaphore `s_frame_done` để đánh thức
 * task đang ngủ chờ ở board_lcd_wait_frame().
 *
 * @param[in] io      Handle LCD panel IO vừa hoàn tất giao dịch.
 * @param[in] event   Con trỏ dữ liệu sự kiện từ driver esp_lcd (hiện là struct rỗng).
 * @param[in] context Con trỏ dữ liệu người dùng (không dùng, truyền NULL).
 * @return `true` nếu việc nhả semaphore làm một task ưu tiên cao hơn sẵn sàng chạy (để driver yêu cầu đổi ngữ cảnh).
 */
static bool on_frame_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *context)
{
    BaseType_t has_woken = pdFALSE;

    /*
     * [Thư viện: xSemaphoreGiveFromISR] (FreeRTOS - freertos/semphr.h)
     * - Đầu vào: s_frame_done (handle semaphore), &has_woken (cờ báo có đánh thức task ưu tiên cao hơn không).
     * - Chức năng: Nhả semaphore an toàn từ bên trong trình phục vụ ngắt (không block).
     * - Đầu ra: Cập nhật *has_woken = pdTRUE nếu cần chuyển ngữ cảnh ngay sau ISR; trả về pdPASS/errQUEUE_FULL.
     */
    xSemaphoreGiveFromISR(s_frame_done, &has_woken);
    return has_woken == pdTRUE;
}

/**
 * @brief Khởi tạo semaphore đồng bộ, chân đèn nền, bus SPI2 (DMA), giao tiếp IO và panel ST7789.
 *
 * Trình tự bắt buộc của `esp_lcd`:
 * tạo bus SPI -> tạo panel IO SPI -> tạo panel ST7789 -> reset -> init -> cấu hình đảo màu/bật màn -> bật đèn nền.
 *
 * @return ESP_OK nếu toàn bộ chuỗi khởi tạo thành công; mã lỗi esp_err_t tại bước lỗi đầu tiên.
 */
esp_err_t board_lcd_init(void)
{
    /*
     * [Thư viện: xSemaphoreCreateBinary] (FreeRTOS - freertos/semphr.h)
     * - Đầu vào: Không có tham số.
     * - Chức năng: Cấp phát động một semaphore nhị phân trong RAM với trạng thái ban đầu là "trống" (0).
     * - Đầu ra: Trả về SemaphoreHandle_t hợp lệ, hoặc NULL nếu thiếu heap.
     */
    s_frame_done = xSemaphoreCreateBinary();

    /*
     * [Macro thư viện: ESP_RETURN_ON_FALSE] (esp_check.h)
     * - Đầu vào: Điều kiện kiểm tra (s_frame_done khác NULL), mã lỗi trả về (ESP_ERR_NO_MEM), TAG và chuỗi log.
     * - Chức năng: Nếu điều kiện sai thì log lỗi và return ngay khỏi hàm hiện tại với mã lỗi chỉ định.
     * - Đầu ra: Thoát hàm với ESP_ERR_NO_MEM nếu s_frame_done == NULL; ngược lại chạy tiếp.
     */
    ESP_RETURN_ON_FALSE(s_frame_done, ESP_ERR_NO_MEM, TAG, "semaphore");

    const gpio_config_t backlight = {.pin_bit_mask = 1ULL << LCD_BLK_GPIO, .mode = GPIO_MODE_OUTPUT};

    /*
     * [Thư viện: gpio_config] (driver/gpio.h)
     * - Đầu vào: &backlight (cấu hình bitmask chọn GPIO6, chế độ xuất tín hiệu GPIO_MODE_OUTPUT).
     * - Chức năng: Ghi đè cấu hình hướng, pull-up/pull-down và ngắt cho các chân trong bitmask.
     * - Đầu ra: Trả về ESP_OK nếu thành công, hoặc ESP_ERR_INVALID_ARG nếu tham số sai.
     *
     * [Macro thư viện: ESP_RETURN_ON_ERROR] (esp_check.h)
     * - Đầu vào: Biểu thức trả về esp_err_t, TAG và thông điệp log.
     * - Chức năng: Nếu kết quả khác ESP_OK thì in lỗi và return ngay chính mã lỗi đó ra cho bên gọi.
     * - Đầu ra: Trả lỗi sớm khi thất bại; tiếp tục thực thi nếu kết quả là ESP_OK.
     */
    ESP_RETURN_ON_ERROR(gpio_config(&backlight), TAG, "blk");

    /*
     * [Thư viện: gpio_set_level] (driver/gpio.h)
     * - Đầu vào: Số chân LCD_BLK_GPIO (6) và mức logic 0 (tắt đèn nền trước khi màn hình khởi tạo xong).
     * - Chức năng: Đặt mức điện áp đầu ra của chân GPIO thành thấp (0) hoặc cao (1).
     * - Đầu ra: Trả về ESP_OK nếu số chân hợp lệ, hoặc ESP_ERR_INVALID_ARG.
     */
    ESP_RETURN_ON_ERROR(gpio_set_level(LCD_BLK_GPIO, 0), TAG, "blk");

    const spi_bus_config_t bus = {
        .sclk_io_num = LCD_SCL_GPIO,
        .mosi_io_num = LCD_SDA_GPIO,
        .miso_io_num = -1,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOARD_LCD_WIDTH * BOARD_LCD_HEIGHT * sizeof(uint16_t),
    };

    /*
     * [Thư viện: spi_bus_initialize] (driver/spi_master.h / spi_common.h)
     * - Đầu vào: LCD_SPI_HOST (SPI2_HOST), &bus (chân SCLK/MOSI và kích thước tối đa 1 khung = 115.200 byte),
     *            SPI_DMA_CH_AUTO (để driver tự chọn kênh DMA rảnh).
     * - Chức năng: Khởi tạo phần cứng SPI2, định tuyến chân qua GPIO Matrix và gắn kênh DMA cho truyền khối lớn.
     * - Đầu ra: Trả về ESP_OK nếu thành công; ESP_ERR_INVALID_STATE / ESP_ERR_NOT_FOUND / ESP_ERR_NO_MEM nếu lỗi.
     */
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi");

    // Module không có chân CS nên phải dùng SPI mode 3 (SCL nghỉ ở mức cao).
    const esp_lcd_panel_io_spi_config_t io_config = {
        .cs_gpio_num = -1,
        .dc_gpio_num = LCD_DC_GPIO,
        .spi_mode = 3,
        .pclk_hz = LCD_CLOCK_HZ,
        .trans_queue_depth = 10,
        .on_color_trans_done = on_frame_done,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;

    /*
     * [Thư viện: esp_lcd_new_panel_io_spi] (esp_lcd_io_spi.h)
     * - Đầu vào: Bus SPI2_HOST, &io_config (SPI mode 3, 20 MHz, không CS, chân DC, hàng đợi 10 lệnh, callback xong khung).
     * - Chức năng: Tạo lớp giao tiếp IO trừu tượng hóa việc bật/tắt chân DC khi gửi lệnh (8 bit) và dữ liệu màu qua SPI.
     * - Đầu ra: Ghi handle IO mới vào &io; trả về ESP_OK hoặc ESP_ERR_INVALID_ARG / ESP_ERR_NO_MEM.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)LCD_SPI_HOST, &io_config, &io), TAG, "io");

    const esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = LCD_RES_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };

    /*
     * [Thư viện: esp_lcd_new_panel_st7789] (esp_lcd_panel_st7789.h)
     * - Đầu vào: io (handle giao tiếp SPI), &panel_config (chân RES=15, thứ tự RGB, độ sâu 16 bpp RGB565).
     * - Chức năng: Cấp phát đối tượng driver đặc thù cho chip điều khiển màn hình ST7789.
     * - Đầu ra: Ghi handle panel vào &s_panel; trả về ESP_OK hoặc ESP_ERR_INVALID_ARG / ESP_ERR_NO_MEM.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io, &panel_config, &s_panel), TAG, "panel");

    /*
     * [Thư viện: esp_lcd_panel_reset] (esp_lcd_panel_ops.h)
     * - Đầu vào: s_panel (handle panel ST7789).
     * - Chức năng: Kéo chân reset cứng (GPIO15) hoặc gửi lệnh SWRESET để đưa ST7789 về trạng thái mặc định; bắt buộc gọi trước init.
     * - Đầu ra: Trả về ESP_OK khi reset hoàn tất.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(s_panel), TAG, "reset");

    /*
     * [Thư viện: esp_lcd_panel_init] (esp_lcd_panel_ops.h)
     * - Đầu vào: s_panel (handle panel đã reset).
     * - Chức năng: Gửi chuỗi lệnh khởi tạo thanh ghi nội bộ của ST7789 (thoát chế độ ngủ, đặt định dạng màu 16-bit, hướng quét).
     * - Đầu ra: Trả về ESP_OK khi màn hình sẵn sàng nhận khung ảnh.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(s_panel), TAG, "init");

    /*
     * [Thư viện: esp_lcd_panel_invert_color] (esp_lcd_panel_ops.h)
     * - Đầu vào: s_panel và `true` (bật đảo bit dữ liệu màu).
     * - Chức năng: Gửi lệnh đảo cực hiển thị phần cứng vì tấm nền IPS trên board bị ngược màu nếu không đảo.
     * - Đầu ra: Trả về ESP_OK khi lệnh cấu hình gửi xong.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(s_panel, true), TAG, "invert"); // tấm IPS cần đảo màu

    /*
     * [Thư viện: esp_lcd_panel_disp_on_off] (esp_lcd_panel_ops.h)
     * - Đầu vào: s_panel và `true` (bật hiển thị).
     * - Chức năng: Gửi lệnh DISPON để IC ST7789 bắt đầu xuất hình ảnh từ GRAM nội bộ ra tấm nền LCD.
     * - Đầu ra: Trả về ESP_OK hoặc ESP_ERR_NOT_SUPPORTED.
     */
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(s_panel, true), TAG, "on");

    // Bật đèn nền lên mức cao (1) sau khi màn hình đã khởi tạo xong để tránh nhiễu rác lúc bật nguồn.
    return gpio_set_level(LCD_BLK_GPIO, 1);
}

/**
 * @brief Khởi chạy truyền bất đồng bộ toàn bộ bộ đệm 240x240 pixel lên màn hình ST7789.
 *
 * Hàm chỉ nạp giao dịch DMA vào hàng đợi rồi trả về ngay; ngắt kết thúc DMA sẽ gọi
 * on_frame_done() để nhả semaphore.
 *
 * @param[in] frame Con trỏ tới mảng 240*240 giá trị uint16_t (RGB565 đảo byte) nằm trong DMA RAM.
 * @return ESP_OK nếu đẩy giao dịch vào hàng đợi thành công; mã lỗi esp_err_t nếu thất bại.
 */
esp_err_t board_lcd_start_frame(const uint16_t *frame)
{
    /*
     * [Thư viện: esp_lcd_panel_draw_bitmap] (esp_lcd_panel_ops.h)
     * - Đầu vào: s_panel, vùng vẽ x_start=0..x_end=240 (không gồm x_end), y_start=0..y_end=240 (không gồm y_end), con trỏ color_data = frame.
     * - Chức năng: Đặt cửa sổ địa chỉ cột/hàng trên ST7789 rồi xếp hàng truyền vùng pixel qua SPI DMA (chạy nền bất đồng bộ).
     * - Đầu ra: Trả về ESP_OK ngay sau khi đưa giao dịch vào hàng đợi SPI (khi truyền xong thật sự, on_frame_done() sẽ chạy).
     */
    return esp_lcd_panel_draw_bitmap(s_panel, 0, 0, BOARD_LCD_WIDTH, BOARD_LCD_HEIGHT, frame);
}

/**
 * @brief Ngủ chờ tới khi khung hình SPI DMA đang truyền hoàn tất.
 *
 * @return ESP_OK nếu lấy được semaphore `s_frame_done` trong thời hạn `FRAME_TIMEOUT_MS`; ESP_ERR_TIMEOUT nếu quá hạn.
 */
esp_err_t board_lcd_wait_frame(void)
{
    /*
     * [Thư viện: xSemaphoreTake] (FreeRTOS - freertos/semphr.h)
     * - Đầu vào: s_frame_done (semaphore), pdMS_TO_TICKS(FRAME_TIMEOUT_MS) (đổi 500 ms sang số tick RTOS).
     * - Chức năng: Đưa task hiện tại vào trạng thái Blocked chờ semaphore được nhả từ ISR; CPU rảnh cho task khác.
     * - Đầu ra: Trả về pdTRUE nếu lấy được semaphore trước khi hết giờ, hoặc pdFALSE nếu hết timeout.
     */
    const bool is_done = xSemaphoreTake(s_frame_done, pdMS_TO_TICKS(FRAME_TIMEOUT_MS)) == pdTRUE;
    return is_done ? ESP_OK : ESP_ERR_TIMEOUT;
}

/**
 * @brief Gửi trọn một khung hình 240x240 đồng bộ (gọi start rồi chờ wait ngay).
 *
 * @param[in] frame Con trỏ tới bộ đệm khung 240x240 nằm trong RAM hỗ trợ DMA.
 * @return ESP_OK nếu gửi và chờ thành công; mã lỗi esp_err_t nếu start hoặc wait lỗi.
 */
esp_err_t board_lcd_draw_frame(const uint16_t *frame)
{
    ESP_RETURN_ON_ERROR(board_lcd_start_frame(frame), TAG, "draw");
    return board_lcd_wait_frame();
}
