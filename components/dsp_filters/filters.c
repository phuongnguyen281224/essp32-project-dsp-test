/**
 * @file filters.c
 * @brief Cài đặt hai bộ lọc số 1 chiều: Trung bình trượt (FIR) và Kalman (IIR) bằng C thuần.
 *
 * Không phụ thuộc thư viện chuẩn hay phần cứng ngoài `filters.h`.
 * Tham số trạng thái truyền qua con trỏ để có thể chạy nhiều thực thể bộ lọc song song.
 */

#include "filters.h"

/**
 * @brief Cập nhật bộ lọc trung bình trượt với một mẫu đo mới.
 *
 * Dùng bộ đệm vòng cỡ `MOVING_AVG_SIZE`. Khi bộ đệm đã đầy, thay vì trừ phần tử cũ
 * rồi cộng phần tử mới (`sum - old + z`), hàm cộng lại toàn bộ mảng để tránh sai số
 * làm tròn dấu phẩy động IEEE-754 tích lũy dần qua hàng nghìn chu kỳ chạy dài.
 *
 * @param[in,out] f Con trỏ tới trạng thái bộ lọc (phải được zero-init trước lần gọi đầu).
 * @param[in]     z Mẫu tín hiệu đầu vào mới.
 * @return Trung bình cộng của `f->count` mẫu gần nhất.
 */
float moving_avg_update(moving_avg_t *f, float z)
{
    if (f->count == MOVING_AVG_SIZE) {
        f->samples[f->next] = z;
        // Cộng lại từ đầu để sai số làm tròn float không tích lũy.
        f->sum = 0.0f;
        for (int i = 0; i < MOVING_AVG_SIZE; i++) {
            f->sum += f->samples[i];
        }
    } else {
        // Giai đoạn khởi động khi bộ đệm chưa đủ MOVING_AVG_SIZE mẫu: cộng dồn và tăng count.
        f->samples[f->next] = z;
        f->sum += z;
        f->count++;
    }
    // Quay vòng chỉ số ghi đè về 0 khi chạm cuối mảng.
    f->next = (f->next + 1) % MOVING_AVG_SIZE;
    return f->sum / f->count;
}

/**
 * @brief Khởi tạo trạng thái bộ lọc Kalman 1 chiều.
 *
 * Đặt `p = r` để phản ánh rằng ngay sau khi khởi tạo từ một ước lượng `x0`, độ bất định
 * ngang bằng phương sai nhiễu đo `r`, giúp hệ số `k` ở mẫu đầu tiên đạt khoảng 0.5 thay vì 0.
 *
 * @param[out] f  Con trỏ tới struct Kalman cần gán giá trị ban đầu.
 * @param[in]  x0 Ước lượng trạng thái khởi điểm.
 * @param[in]  q  Phương sai nhiễu quá trình mỗi bước.
 * @param[in]  r  Phương sai nhiễu phép đo.
 */
void kalman_init(kalman_t *f, float x0, float q, float r)
{
    *f = (kalman_t){.x = x0, .p = r, .q = q, .r = r};
}

/**
 * @brief Thực hiện một bước lặp Dự đoán & Hiệu chỉnh của bộ lọc Kalman 1 chiều.
 *
 * Bốn phép toán cốt lõi (chỉ giữ trạng thái vô hướng `x` và `p`):
 * 1. Dự đoán bất định mới: `p = p + q` (trạng thái giữ nguyên `x_pred = x`).
 * 2. Tính hệ số Kalman: `k = p / (p + r)`.
 * 3. Cập nhật ước lượng theo sai lệch (innovation) `z - x`: `x = x + k * (z - x)`.
 * 4. Thu hẹp độ bất định sau khi đã có phép đo: `p = (1 - k) * p`.
 *
 * @param[in,out] f Con trỏ tới struct trạng thái Kalman.
 * @param[in]     z Giá trị đo thô mới.
 * @return Ước lượng trạng thái `f->x` sau cập nhật.
 */
float kalman_update(kalman_t *f, float z)
{
    f->p += f->q;                  // dự đoán: càng lâu càng kém chắc chắn
    f->k = f->p / (f->p + f->r);   // cân giữa dự đoán và phép đo
    f->x += f->k * (z - f->x);     // sửa theo sai lệch
    f->p *= 1.0f - f->k;           // sau khi đo thì chắc chắn hơn
    return f->x;
}
