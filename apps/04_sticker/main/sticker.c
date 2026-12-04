/**
 * @file sticker.c
 * @brief Bộ dựng hình 2D thuần toán học (SDF + khử răng cưa viền + alpha blending) cho chú mèo.
 *
 * Module biên dịch với cờ `-O2` (trong main/CMakeLists.txt) để tính hàng chục nghìn pixel
 * trong ~37 ms. File chỉ dùng `board_lcd.h` cho hằng số `BOARD_LCD_WIDTH`/`HEIGHT` và
 * hàm inline thuần bit `board_lcd_rgb()`, không gọi bất kỳ driver phần cứng nào.
 */

#include "sticker.h"

#include <math.h>
#include <stdbool.h>

#include "board_lcd.h"

/** Hằng số Pi kiểu float (tránh ép kiểu double khi tính lượng giác đơn). */
#define PI_F 3.14159265f
/** Hoành độ tâm màn hình 240x240. */
#define CENTER_X 120.0f
/** Tung độ mặt đất nơi chân mèo chạm xuống khi hạ thấp nhất. */
#define GROUND_Y 214.0f
/** Tần số nhịp nhún lên xuống của chú mèo (Hz). */
#define BOUNCE_HZ 1.3f
/** Chu kỳ chớp mắt (giây). */
#define BLINK_PERIOD_S 2.6f
/** Thời lượng một lần nhắm-mở mắt (giây). */
#define BLINK_TIME_S 0.22f
/** Số lượng trái tim bay nổi trên nền cùng lúc. */
#define HEART_COUNT 4
/** Thời gian một trái tim bay hết hành trình từ dưới lên trên (giây). */
#define HEART_PERIOD_S 3.2f
/** Số đốt đoạn thẳng nối tiếp nhau để uốn cong chiếc đuôi mèo. */
#define TAIL_POINTS 10

/**
 * @brief Cấu trúc màu 24-bit RGB888 thuận tiện cho phép nội suy/pha trộn (alpha blending).
 */
typedef struct {
    uint8_t r; /**< Kênh Đỏ (0..255). */
    uint8_t g; /**< Kênh Xanh lá (0..255). */
    uint8_t b; /**< Kênh Xanh dương (0..255). */
} color_t;

/* Bảng màu chủ đề: nền chuyển sắc hồng-kem, lông cam, chi tiết hồng/trắng/nâu mắt. */
static const color_t BG_TOP = {255, 226, 236}, BG_BOTTOM = {255, 244, 222};
static const color_t FUR = {255, 190, 110}, FUR_DARK = {236, 150, 70}, CREAM = {255, 243, 220};
static const color_t PINK = {255, 150, 165}, EYE = {62, 40, 40}, WHITE = {255, 255, 255}, HEART = {255, 92, 130};

/** Con trỏ trỏ tới bộ đệm đích của khung hình đang vẽ trong lời gọi sticker_render(). */
static uint16_t *s_frame;

/**
 * @brief Pha trộn (alpha blend) màu `c` với độ đục `alpha` lên điểm ảnh `(x, y)` trong `s_frame`.
 *
 * Nếu `alpha >= 1.0f` thì ghi đè trực tiếp không cần đọc-giải mã pixel nền. Khi bán trong suốt,
 * phải đảo ngược 2 byte RGB565 đang lưu trong bộ đệm về RGB888, nội suy tuyến tính từng kênh,
 * rồi đóng gói lại sang RGB565 big-endian qua `board_lcd_rgb()`.
 *
 * @param[in] x     Hoành độ pixel hợp lệ (0 .. BOARD_LCD_WIDTH - 1).
 * @param[in] y     Tung độ pixel hợp lệ (0 .. BOARD_LCD_HEIGHT - 1).
 * @param[in] c     Màu tiền cảnh RGB888.
 * @param[in] alpha Độ phủ/trong suốt (<= 0 bỏ qua, >= 1 đè hoàn toàn, ở giữa thì pha trộn).
 */
static void blend(int x, int y, color_t c, float alpha)
{
    if (alpha <= 0.0f) {
        return;
    }
    uint16_t *pixel = &s_frame[y * BOARD_LCD_WIDTH + x];
    if (alpha >= 1.0f) {
        /*
         * [Component nội bộ: board_lcd_rgb] (board_lcd.h - hàm static inline thuần toán)
         * - Đầu vào: 3 kênh 8-bit r, g, b.
         * - Chức năng: Chuyển RGB888 -> RGB565 và đảo byte cao/thấp đúng thứ tự màn hình ST7789.
         * - Đầu ra: Giá trị pixel 16-bit để ghi vào bộ đệm khung hình.
         */
        *pixel = board_lcd_rgb(c.r, c.g, c.b);
        return;
    }
    const uint16_t old = (uint16_t)((*pixel >> 8) | (*pixel << 8));
    const int r = (old >> 8) & 0xF8, g = (old >> 3) & 0xFC, b = (old << 3) & 0xF8;
    *pixel = board_lcd_rgb((uint8_t)(r + (c.r - r) * alpha), (uint8_t)(g + (c.g - g) * alpha), (uint8_t)(b + (c.b - b) * alpha));
}

/**
 * @brief Kẹp một số thực `v` sang số nguyên trong đoạn [0, max] để giới hạn khung bao (bounding box).
 *
 * @param[in] v   Tọa độ thực cần cắt biên.
 * @param[in] max Cận trên nguyên cho phép (ví dụ chiều rộng/cao trừ 1).
 * @return Số nguyên nằm trong [0, max].
 */
static int clamp_int(float v, int max)
{
    return v < 0 ? 0 : v > max ? max : (int)v;
}

/**
 * @brief Kẹp một số thực `v` vào đoạn [0.0f, 1.0f] dùng làm độ phủ khử răng cưa (coverage).
 *
 * @param[in] v Giá trị thực bất kỳ.
 * @return Giá trị float nằm gọn trong [0.0f, 1.0f].
 */
static float clamp01(float v)
{
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

/**
 * @brief Vẽ hình elip tâm `(cx, cy)`, bán trục `(rx, ry)` có khử răng cưa (anti-aliasing) mượt ở viền.
 *
 * Tối ưu tốc độ cho vi điều khiển: chỉ duyệt hình chữ nhật bao quanh elip (bounding box).
 * Vùng lõi bên trong (`d2 <= inside`) và ngoài hẳn (`d2 >= outside`) chỉ so sánh bình phương khoảng cách,
 * tránh gọi `sqrtf()` cho đa số pixel; chỉ những pixel nằm đúng dải viền dày ~1 px mới tính căn bậc hai
 * để nội suy độ mờ `alpha`.
 *
 * @param[in] cx    Hoành độ tâm elip.
 * @param[in] cy    Tung độ tâm elip.
 * @param[in] rx    Bán kính theo trục X (> 0).
 * @param[in] ry    Bán kính theo trục Y (> 0).
 * @param[in] c     Màu tô RGB888.
 * @param[in] alpha Độ đục tổng thể (0..1).
 */
static void ellipse(float cx, float cy, float rx, float ry, color_t c, float alpha)
{
    const int x0 = clamp_int(cx - rx - 1, BOARD_LCD_WIDTH - 1), x1 = clamp_int(cx + rx + 2, BOARD_LCD_WIDTH - 1);
    const int y0 = clamp_int(cy - ry - 1, BOARD_LCD_HEIGHT - 1), y1 = clamp_int(cy + ry + 2, BOARD_LCD_HEIGHT - 1);
    const float smooth = rx < ry ? rx : ry;
    const float edge = 0.5f / smooth;
    const float inside = edge < 1.0f ? (1.0f - edge) * (1.0f - edge) : 0.0f;
    const float outside = (1.0f + edge) * (1.0f + edge);
    for (int y = y0; y <= y1; y++) {
        const float dy = (y - cy) / ry;
        for (int x = x0; x <= x1; x++) {
            const float dx = (x - cx) / rx;
            const float d2 = dx * dx + dy * dy;
            if (d2 <= inside) {
                blend(x, y, c, alpha);
            } else if (d2 < outside) { // chỉ viền mới cần căn bậc hai
                /*
                 * [Thư viện chuẩn C: sqrtf] (math.h)
                 * - Đầu vào: d2 >= 0 (bình phương khoảng cách chuẩn hóa tới tâm elip).
                 * - Chức năng: Tính căn bậc hai float để suy ra khoảng cách thực tới đường biên (độ rộng ~1 px).
                 * - Đầu ra: Độ dài float dùng tính hệ số phủ mượt ở viền.
                 */
                blend(x, y, c, alpha * clamp01(0.5f - (sqrtf(d2) - 1.0f) * smooth));
            }
        }
    }
}

/**
 * @brief Vẽ đoạn thẳng đầu tròn có bán kính đổi tuyến tính từ `ra` (tại đầu A) tới `rb` (tại đầu B).
 *
 * Dùng hình học SDF (Signed Distance Field) của đoạn thẳng: chiếu điểm `(x, y)` lên đoạn AB
 * để tìm tỉ lệ `h in [0, 1]`, tính khoảng cách vuông góc tới trục đoạn thẳng rồi so với bán kính
 * nội suy `ra + (rb - ra) * h`, kèm khử răng cưa 1 pixel ở mép ngoài.
 *
 * @param[in] ax, ay Tọa độ điểm đầu A.
 * @param[in] bx, by Tọa độ điểm đầu B.
 * @param[in] ra     Bán kính tại đầu A.
 * @param[in] rb     Bán kính tại đầu B.
 * @param[in] c      Màu tô RGB888.
 */
static void cone(float ax, float ay, float bx, float by, float ra, float rb, color_t c)
{
    /*
     * [Thư viện chuẩn C: fmaxf, fminf] (math.h)
     * - Đầu vào: Hai giá trị float (tọa độ hoặc bán kính).
     * - Chức năng: Tìm giá trị lớn nhất/nhỏ nhất để xác định khung bao chữ nhật hẹp nhất chứa hình nón
     *              và tránh chia cho 0 (`inv_len2`) khi A trùng B.
     * - Đầu ra: Giá trị float lớn hơn hoặc nhỏ hơn trong hai đầu vào.
     */
    const float big = fmaxf(ra, rb);
    const int x0 = clamp_int(fminf(ax, bx) - big - 1, BOARD_LCD_WIDTH - 1), x1 = clamp_int(fmaxf(ax, bx) + big + 2, BOARD_LCD_WIDTH - 1);
    const int y0 = clamp_int(fminf(ay, by) - big - 1, BOARD_LCD_HEIGHT - 1), y1 = clamp_int(fmaxf(ay, by) + big + 2, BOARD_LCD_HEIGHT - 1);
    const float ex = bx - ax, ey = by - ay;
    const float inv_len2 = 1.0f / fmaxf(ex * ex + ey * ey, 0.001f);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float px = x - ax, py = y - ay;
            const float h = clamp01((px * ex + py * ey) * inv_len2);
            const float dx = px - ex * h, dy = py - ey * h;
            const float d2 = dx * dx + dy * dy;
            const float outer = ra + (rb - ra) * h + 0.5f;
            if (d2 >= outer * outer) {
                continue;
            }
            const bool is_inside = outer > 1.0f && d2 <= (outer - 1.0f) * (outer - 1.0f);
            blend(x, y, c, is_inside ? 1.0f : clamp01(outer - sqrtf(d2)));
        }
    }
}

/**
 * @brief Vẽ nét thẳng đầu tròn có độ dày đồng nhất (trường hợp riêng của `cone` với `ra == rb`).
 *
 * @param[in] ax, ay Tọa độ đầu A.
 * @param[in] bx, by Tọa độ đầu B.
 * @param[in] radius Bán kính nét vẽ.
 * @param[in] c      Màu tô RGB888.
 */
static void capsule(float ax, float ay, float bx, float by, float radius, color_t c)
{
    cone(ax, ay, bx, by, radius, radius, c);
}

/**
 * @brief Vẽ nửa dưới hình elip bằng 6 đoạn `capsule` nối tiếp (dùng vẽ miệng chữ w và mắt cười).
 *
 * @param[in] cx, cy Tâm cung tròn.
 * @param[in] rx, ry Bán kính ngang và dọc của cung.
 * @param[in] radius Độ dày nét vẽ.
 * @param[in] c      Màu nét RGB888.
 */
static void arc(float cx, float cy, float rx, float ry, float radius, color_t c)
{
    const int steps = 6;
    for (int i = 0; i < steps; i++) {
        const float a = PI_F * i / steps, b = PI_F * (i + 1) / steps;

        /*
         * [Thư viện chuẩn C: cosf, sinf] (math.h)
         * - Đầu vào: Góc `a`, `b` tính bằng radian (từ 0 tới pi ứng với nửa dưới trên tọa độ màn hình Y hướng xuống).
         * - Chức năng: Tính tọa độ các đỉnh chia đều trên nửa cung elip.
         * - Đầu ra: Giá trị cos/sin float trong [-1.0f, 1.0f].
         */
        capsule(cx + rx * cosf(a), cy + ry * sinf(a), cx + rx * cosf(b), cy + ry * sinf(b), radius, c);
    }
}

/**
 * @brief Vẽ một hình trái tim mượt bằng phương trình ẩn `(u^2 + v^2 - 1)^3 - u^2 * v^3 = 0`.
 *
 * Dùng phép xấp xỉ khoảng cách dấu (SDF) theo công thức Taubin: chia giá trị hàm ẩn `f`
 * cho độ lớn vector gradient `|(df/du, df/dv)|` để biến đổi giá trị đại số thành khoảng cách
 * gần đúng theo đơn vị pixel, giúp viền trái tim có độ mịn khử răng cưa đều ở mọi chỗ cong.
 *
 * @param[in] cx, cy Tâm trái tim.
 * @param[in] size   Hệ số kích thước trái tim (pixel).
 * @param[in] c      Màu trái tim RGB888.
 * @param[in] alpha  Độ mờ/trong suốt (0..1).
 */
static void heart(float cx, float cy, float size, color_t c, float alpha)
{
    const int x0 = clamp_int(cx - size * 1.3f, BOARD_LCD_WIDTH - 1), x1 = clamp_int(cx + size * 1.3f + 1, BOARD_LCD_WIDTH - 1);
    const int y0 = clamp_int(cy - size * 1.3f, BOARD_LCD_HEIGHT - 1), y1 = clamp_int(cy + size * 1.3f + 1, BOARD_LCD_HEIGHT - 1);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            const float u = (x - cx) / size, v = (cy - y) / size;
            const float k = u * u + v * v - 1.0f;
            const float f = k * k * k - u * u * v * v * v;
            const float gu = 6 * u * k * k - 2 * u * v * v * v, gv = 6 * v * k * k - 3 * u * u * v * v;
            const float distance = f * size / (sqrtf(gu * gu + gv * gv) + 0.05f); // chia gradient để viền mượt
            blend(x, y, c, alpha * clamp01(0.5f - distance));
        }
    }
}

/**
 * @brief Vẽ nền chuyển sắc dọc (gradient) từ `BG_TOP` sang `BG_BOTTOM` và các trái tim bay lên.
 *
 * @param[in] seconds Thời gian trôi qua (giây) điều khiển vị trí và độ mờ của 4 trái tim.
 */
static void draw_background(float seconds)
{
    for (int y = 0; y < BOARD_LCD_HEIGHT; y++) {
        const float t = (float)y / BOARD_LCD_HEIGHT;
        const uint16_t color = board_lcd_rgb((uint8_t)(BG_TOP.r + (BG_BOTTOM.r - BG_TOP.r) * t),
                                             (uint8_t)(BG_TOP.g + (BG_BOTTOM.g - BG_TOP.g) * t),
                                             (uint8_t)(BG_TOP.b + (BG_BOTTOM.b - BG_TOP.b) * t));
        for (int x = 0; x < BOARD_LCD_WIDTH; x++) {
            s_frame[y * BOARD_LCD_WIDTH + x] = color;
        }
    }
    for (int i = 0; i < HEART_COUNT; i++) {
        const float phase = seconds / HEART_PERIOD_S + (float)i / HEART_COUNT;

        /*
         * [Thư viện chuẩn C: floorf] (math.h)
         * - Đầu vào: `phase` (số chu kỳ tích lũy dạng float).
         * - Chức năng: Làm tròn xuống số nguyên gần nhất không vượt quá `phase` để lấy phần thập phân `t in [0, 1)`.
         * - Đầu ra: Giá trị phần nguyên kiểu float.
         */
        const float t = phase - floorf(phase);
        const float base_x = (i % 2 ? 206.0f : 34.0f) + (i / 2 ? 10.0f : -10.0f);
        heart(base_x + 8.0f * sinf(2 * PI_F * t + i), 190.0f - 175.0f * t, 8.0f + 3.0f * (i % 3), HEART, sinf(PI_F * t));
    }
}

/**
 * @brief Vẽ khuôn mặt chú mèo (mắt mở có đốm sáng hoặc nhắm cười, má hồng, râu, mũi, miệng) quanh `(x, y)`.
 *
 * @param[in] x, y    Tâm vùng khuôn mặt.
 * @param[in] seconds Thời gian trôi qua (giây) để điều khiển chu kỳ chớp mắt.
 */
static void draw_face(float x, float y, float seconds)
{
    /*
     * [Thư viện chuẩn C: fmodf, fabsf] (math.h)
     * - Đầu vào: `seconds` và chu kỳ `BLINK_PERIOD_S` cho fmodf; biểu thức tuyến tính cho fabsf.
     * - Chức năng: fmodf lấy phần dư thực của `seconds / 2.6s` để lặp chu kỳ chớp mắt;
     *              fabsf tạo dạng sóng tam giác (mở -> nhắm -> mở) trong khoảng 0.22 giây.
     * - Đầu ra: `open` biến thiên từ 1.0 (mở) -> 0.0 (nhắm) -> 1.0.
     */
    const float blink_t = fmodf(seconds, BLINK_PERIOD_S);
    const float open = blink_t < BLINK_TIME_S ? fabsf(1.0f - 2.0f * blink_t / BLINK_TIME_S) : 1.0f;
    for (int side = -1; side <= 1; side += 2) {
        const float ex = x + side * 29.0f;
        if (open < 0.25f) {
            arc(ex, y - 2, 10, 6, 2.0f, EYE);
        } else {
            ellipse(ex, y, 12, 15 * open, EYE, 1);
            ellipse(ex - 4, y - 5 * open, 4.5f, 5 * open, WHITE, 1);
            ellipse(ex + 4, y + 6 * open, 2.3f, 2.5f * open, WHITE, 0.9f);
        }
        ellipse(x + side * 47.0f, y + 19, 12, 7, PINK, 0.65f);
        capsule(x + side * 58.0f, y + 10, x + side * 82.0f, y + 6, 1.0f, EYE);
        capsule(x + side * 58.0f, y + 17, x + side * 82.0f, y + 20, 1.0f, EYE);
        arc(x + side * 6.0f, y + 22, 6, 5, 1.5f, EYE);
    }
    ellipse(x, y + 17, 5, 3.5f, PINK, 1);
}

/**
 * @brief Dựng toàn bộ khung hình hoạt hình chú mèo ở thời điểm `seconds` vào `frame`.
 *
 * Thứ tự vẽ theo lớp từ xa tới gần (Painter's algorithm):
 * nền + tim bay -> bóng dưới đất -> đuôi uốn cong -> thân + chân -> tai + đầu + vệt trán + mặt -> tay vẫy.
 * Áp dụng hiệu ứng co dãn bảo toàn diện tích (`squash` & `stretch = 2 - squash`) theo nhịp nhảy `hop`.
 *
 * @param[out] frame   Bộ đệm đích 240x240 RGB565 (đảo byte cho ST7789).
 * @param[in]  seconds Thời gian đã trôi qua (giây).
 */
void sticker_render(uint16_t *frame, float seconds)
{
    s_frame = frame;
    draw_background(seconds);

    // Nhún: hop từ 0 tới 1, sát đất thì bẹt ra, trên cao thì dài ra.
    const float hop = fabsf(sinf(PI_F * BOUNCE_HZ * seconds));
    const float squash = 1.08f - 0.12f * hop;
    const float stretch = 2.0f - squash;
    const float lift = 22.0f * hop;
    const float foot = GROUND_Y - lift;
    const float tilt = 4.0f * sinf(PI_F * BOUNCE_HZ * seconds);

    ellipse(CENTER_X, GROUND_Y + 6, 62 - 18 * hop, 8 - 2 * hop, FUR_DARK, 0.28f);

    const float wag = sinf(2 * PI_F * 1.6f * seconds);
    float tx = CENTER_X + 34, ty = foot - 14;
    for (int i = 1; i <= TAIL_POINTS; i++) {
        const float angle = 0.15f + 0.16f * i + 0.07f * i * wag;
        const float nx = tx + 6.5f * cosf(angle), ny = ty - 6.5f * sinf(angle);
        capsule(tx, ty, nx, ny, 8, i > TAIL_POINTS - 3 ? CREAM : FUR_DARK);
        tx = nx;
        ty = ny;
    }

    ellipse(CENTER_X, foot - 30 * stretch, 46 * squash, 34 * stretch, FUR, 1);
    ellipse(CENTER_X, foot - 25 * stretch, 28 * squash, 25 * stretch, CREAM, 1);
    for (int side = -1; side <= 1; side += 2) {
        ellipse(CENTER_X + side * 25 * squash, foot - 4, 17, 10, FUR, 1);
        ellipse(CENTER_X + side * 25 * squash, foot - 1, 10, 5, CREAM, 1);
    }

    const float hx = CENTER_X + tilt, hy = foot - 98 * stretch;
    for (int side = -1; side <= 1; side += 2) {
        cone(hx + side * 42 * squash, hy - 30, hx + side * 57 * squash, hy - 70 * stretch, 25, 4.5f, FUR);
        cone(hx + side * 44 * squash, hy - 32, hx + side * 54 * squash, hy - 60 * stretch, 14, 2.5f, PINK);
    }
    ellipse(hx, hy, 72 * squash, 56 * stretch, FUR, 1);
    ellipse(hx, hy + 28, 38 * squash, 25, CREAM, 1);
    for (int i = -1; i <= 1; i++) {
        capsule(hx + i * 14, hy - 50 * stretch + 4 * (i != 0), hx + i * 12, hy - 34 * stretch, 3.5f, FUR_DARK);
    }
    draw_face(hx, hy + 6, seconds);

    // Hai chân trước vẫy nhẹ.
    const float wave = 5.0f * sinf(2 * PI_F * BOUNCE_HZ * seconds);
    ellipse(CENTER_X - 33, foot - 44 + wave, 11, 14, FUR, 1);
    ellipse(CENTER_X + 33, foot - 44 - wave, 11, 14, FUR, 1);
}
