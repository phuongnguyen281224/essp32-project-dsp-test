/**
 * @file filters.h
 * @brief Giao diện công khai của thư viện lọc tín hiệu số 1 chiều viết bằng C thuần.
 *
 * Thư viện này độc lập hoàn toàn với phần cứng và ESP-IDF (không include driver hay RTOS),
 * chỉ dùng phép toán dấu phẩy động chuẩn để dễ kiểm thử trên PC và tái sử dụng cho nhiều cảm biến.
 * Bao gồm 2 bộ lọc kinh điển:
 * - Trung bình trượt (Moving Average - bộ lọc FIR).
 * - Bộ lọc Kalman 1 chiều (1D Kalman Filter - bộ lọc IIR thích nghi hệ số K).
 */
#pragma once

/** Số lượng mẫu tối đa được lưu trong cửa sổ trượt của bộ lọc trung bình trượt. */
#define MOVING_AVG_SIZE 16

/**
 * @brief Trạng thái của bộ lọc trung bình trượt (Moving Average - FIR).
 *
 * Hoạt động như một bộ đệm vòng (circular buffer) nhớ tối đa MOVING_AVG_SIZE mẫu gần nhất;
 * giá trị đầu ra là trung bình cộng của các mẫu hiện có trong cửa sổ.
 */
typedef struct {
    float samples[MOVING_AVG_SIZE]; /**< Bộ đệm vòng lưu các mẫu gần nhất. */
    float sum;                      /**< Tổng các mẫu hiện có trong bộ đệm. */
    int next;                       /**< Chỉ số ô sẽ ghi đè ở lần cập nhật tiếp theo (0 .. MOVING_AVG_SIZE-1). */
    int count;                      /**< Số mẫu hợp lệ đã nạp (tăng từ 0 lên tối đa MOVING_AVG_SIZE). */
} moving_avg_t;

/**
 * @brief Trạng thái của bộ lọc Kalman một chiều (1D Kalman Filter).
 *
 * Giả định mô hình hệ thống bậc 0 (hằng số có trôi chậm): giá trị thật giữa hai lần lấy mẫu
 * gần như giữ nguyên, chỉ lệch đi một lượng nhiễu quá trình có phương sai q.
 */
typedef struct {
    float x; /**< Ước lượng trạng thái hiện tại (ví dụ: nhiệt độ đã lọc). */
    float p; /**< Phương sai sai số ước lượng (độ bất định của x; càng nhỏ càng chắc chắn). */
    float q; /**< Phương sai nhiễu quá trình (cho biết tín hiệu thật được phép trôi nhanh cỡ nào). */
    float r; /**< Phương sai nhiễu phép đo (độ ồn của cảm biến đầu vào). */
    float k; /**< Hệ số khuếch đại Kalman ở bước vừa rồi: 0 = tin dự đoán, 1 = tin hoàn toàn phép đo. */
} kalman_t;

/**
 * @brief Nạp thêm một mẫu mới vào bộ lọc trung bình trượt và trả về giá trị đã lọc.
 *
 * Trong (MOVING_AVG_SIZE - 1) mẫu đầu tiên khi bộ đệm chưa đầy, hàm chia cho `count`
 * thực tế để tránh bị kéo tụt về 0 bởi các ô trống. Khi gọi lần đầu trên struct mới,
 * bên gọi cần khởi tạo vùng nhớ struct bằng 0 (ví dụ `{0}` hoặc biến toàn cục).
 *
 * @param[in,out] f Con trỏ tới struct trạng thái bộ lọc (cập nhật tại chỗ).
 * @param[in]     z Giá trị mẫu thô mới đo được.
 * @return Giá trị trung bình cộng của các mẫu hiện có trong cửa sổ trượt.
 */
float moving_avg_update(moving_avg_t *f, float z);

/**
 * @brief Khởi tạo trạng thái ban đầu cho bộ lọc Kalman một chiều.
 *
 * Gán ước lượng ban đầu `x = x0` và đặt độ bất định ban đầu `p = r` (tức độ tin cậy
 * ban đầu ngang với độ chính xác của một phép đo đơn lẻ).
 *
 * @param[out] f  Con trỏ tới struct trạng thái Kalman cần khởi tạo.
 * @param[in]  x0 Giá trị ước lượng ban đầu (thường lấy từ trung bình lúc hiệu chuẩn).
 * @param[in]  q  Phương sai nhiễu quá trình (> 0). Lớn thì bám nhanh nhưng ít mượt hơn.
 * @param[in]  r  Phương sai nhiễu phép đo (> 0). Lớn thì lọc mạnh hơn nhưng đáp ứng chậm hơn.
 */
void kalman_init(kalman_t *f, float x0, float q, float r);

/**
 * @brief Thực hiện một chu kỳ Dự đoán - Cập nhật của bộ lọc Kalman với mẫu đo mới.
 *
 * @param[in,out] f Con trỏ tới struct trạng thái Kalman đã được khởi tạo bằng kalman_init().
 * @param[in]     z Giá trị phép đo thô mới thu được.
 * @return Giá trị ước lượng trạng thái `f->x` sau khi dung hòa giữa dự đoán và phép đo.
 */
float kalman_update(kalman_t *f, float z);
