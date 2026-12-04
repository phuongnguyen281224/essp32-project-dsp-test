#include "filters.h"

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
        f->samples[f->next] = z;
        f->sum += z;
        f->count++;
    }
    f->next = (f->next + 1) % MOVING_AVG_SIZE;
    return f->sum / f->count;
}

void kalman_init(kalman_t *f, float x0, float q, float r)
{
    *f = (kalman_t){.x = x0, .p = r, .q = q, .r = r};
}

float kalman_update(kalman_t *f, float z)
{
    f->p += f->q;                  // dự đoán: càng lâu càng kém chắc chắn
    f->k = f->p / (f->p + f->r);   // cân giữa dự đoán và phép đo
    f->x += f->k * (z - f->x);     // sửa theo sai lệch
    f->p *= 1.0f - f->k;           // sau khi đo thì chắc chắn hơn
    return f->x;
}
