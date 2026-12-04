#include "sticker.h"

#include <math.h>
#include <stdbool.h>

#include "board_lcd.h"

#define PI_F 3.14159265f
#define CENTER_X 120.0f
#define GROUND_Y 214.0f
#define BOUNCE_HZ 1.3f
#define BLINK_PERIOD_S 2.6f
#define BLINK_TIME_S 0.22f
#define HEART_COUNT 4
#define HEART_PERIOD_S 3.2f
#define TAIL_POINTS 10

typedef struct {
    uint8_t r, g, b;
} color_t;

static const color_t BG_TOP = {255, 226, 236}, BG_BOTTOM = {255, 244, 222};
static const color_t FUR = {255, 190, 110}, FUR_DARK = {236, 150, 70}, CREAM = {255, 243, 220};
static const color_t PINK = {255, 150, 165}, EYE = {62, 40, 40}, WHITE = {255, 255, 255}, HEART = {255, 92, 130};

static uint16_t *s_frame;

static void blend(int x, int y, color_t c, float alpha)
{
    if (alpha <= 0.0f) {
        return;
    }
    uint16_t *pixel = &s_frame[y * BOARD_LCD_WIDTH + x];
    if (alpha >= 1.0f) {
        *pixel = board_lcd_rgb(c.r, c.g, c.b);
        return;
    }
    const uint16_t old = (uint16_t)((*pixel >> 8) | (*pixel << 8));
    const int r = (old >> 8) & 0xF8, g = (old >> 3) & 0xFC, b = (old << 3) & 0xF8;
    *pixel = board_lcd_rgb((uint8_t)(r + (c.r - r) * alpha), (uint8_t)(g + (c.g - g) * alpha), (uint8_t)(b + (c.b - b) * alpha));
}

static int clamp_int(float v, int max)
{
    return v < 0 ? 0 : v > max ? max : (int)v;
}

static float clamp01(float v)
{
    return v < 0 ? 0 : v > 1 ? 1 : v;
}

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
                blend(x, y, c, alpha * clamp01(0.5f - (sqrtf(d2) - 1.0f) * smooth));
            }
        }
    }
}

// Đoạn thẳng đầu tròn, bán kính đổi dần từ ra (đầu a) tới rb (đầu b).
static void cone(float ax, float ay, float bx, float by, float ra, float rb, color_t c)
{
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

static void capsule(float ax, float ay, float bx, float by, float radius, color_t c)
{
    cone(ax, ay, bx, by, radius, radius, c);
}

// Nửa dưới của vòng tròn: miệng và mắt cười.
static void arc(float cx, float cy, float rx, float ry, float radius, color_t c)
{
    const int steps = 6;
    for (int i = 0; i < steps; i++) {
        const float a = PI_F * i / steps, b = PI_F * (i + 1) / steps;
        capsule(cx + rx * cosf(a), cy + ry * sinf(a), cx + rx * cosf(b), cy + ry * sinf(b), radius, c);
    }
}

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
        const float t = phase - floorf(phase);
        const float base_x = (i % 2 ? 206.0f : 34.0f) + (i / 2 ? 10.0f : -10.0f);
        heart(base_x + 8.0f * sinf(2 * PI_F * t + i), 190.0f - 175.0f * t, 8.0f + 3.0f * (i % 3), HEART, sinf(PI_F * t));
    }
}

static void draw_face(float x, float y, float seconds)
{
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
