#pragma once

#define MOVING_AVG_SIZE 16

// Trung bình trượt: nhớ N mẫu gần nhất, kết quả là trung bình cộng của chúng.
typedef struct {
    float samples[MOVING_AVG_SIZE];
    float sum;
    int next;
    int count;
} moving_avg_t;

// Kalman một chiều, mô hình "nhiệt độ gần như không đổi giữa hai mẫu".
typedef struct {
    float x; // ước lượng hiện tại
    float p; // độ bất định của ước lượng (phương sai)
    float q; // tín hiệu thật trôi bao nhiêu mỗi mẫu (phương sai)
    float r; // nhiễu phép đo (phương sai)
    float k; // hệ số Kalman vừa dùng: 0 = tin dự đoán, 1 = tin phép đo
} kalman_t;

float moving_avg_update(moving_avg_t *f, float z);
void kalman_init(kalman_t *f, float x0, float q, float r);
float kalman_update(kalman_t *f, float z);
