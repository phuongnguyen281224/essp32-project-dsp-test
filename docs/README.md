# Tài liệu dự án DSP trên ESP32-S3

Dự án học xử lý tín hiệu số (DSP) bằng C thuần với ESP-IDF, gồm 4 bài chạy thật trên board.

| Thứ tự | File | Trả lời câu hỏi |
|---|---|---|
| 1 | [01-ban-do-du-an.md](01-ban-do-du-an.md) | Thư mục nào để làm gì? File nào đọc, file nào bỏ qua? |
| 2 | [02-lo-trinh-hoc.md](02-lo-trinh-hoc.md) | Bắt đầu từ đâu, học theo thứ tự nào, khi nào thì sang bước sau? |
| 3 | [03-giai-thich-tung-bai.md](03-giai-thich-tung-bai.md) | Mỗi bài hoạt động ra sao? Bài tập? |
| 4 | [04-chay-va-go-loi.md](04-chay-va-go-loi.md) | Build, nạp, đọc log, debug thế nào? |
| AI | [05-huong-dan-cho-ai.md](05-huong-dan-cho-ai.md) | Antigravity và AI khác phải theo quy tắc nào? |

**Nếu chỉ có 1 giờ**, đọc ba file này:
1. [filters.h](../components/dsp_filters/include/filters.h) và [filters.c](../components/dsp_filters/filters.c): hai bộ lọc, chưa tới 60 dòng.
2. [01_fft/main/main.c](../apps/01_fft/main/main.c): 99 dòng, có sẵn vòng lặp DSP trọn vẹn: tạo tín hiệu, cửa sổ, FFT, tìm đỉnh.
