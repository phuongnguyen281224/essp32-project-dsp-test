---
name: new-app
description: Tạo bài DSP mới trong apps/NN_ten theo quy ước dự án. Dùng khi người dùng muốn thêm bài hoặc app ESP32-S3 mới.
---

1. Số `NN` là số lớn nhất trong `apps/` cộng 1. Tên chữ thường, không dấu, nối bằng `_`.
2. Sao chép `CMakeLists.txt` và `sdkconfig.defaults` từ `apps/01_fft`, đổi `project(...)`. `sdkconfig.defaults` chỉ giữ target và phần riêng; không sao chép `sdkconfig`, `build/`, `managed_components/`, `dependencies.lock`.
3. Tạo `main/CMakeLists.txt` chỉ với component cần dùng, `main/main.c`, và `main/idf_component.yml` nếu cần thư viện ngoài (ví dụ `espressif/esp-dsp`).
4. Thuật toán dùng chung đặt ở `components/dsp_filters` (C thuần, không gọi phần cứng). Chân GPIO và LED lấy từ `components/board`.
5. Có kiểm tra bằng tín hiệu mô phỏng biết trước đáp án, in `PASS` hoặc `FAIL` qua `ESP_LOGI`/`ESP_LOGE`. Nếu chỉ in một lần, chờ khoảng 1500 ms trước khi in để máy tính kịp mở lại cổng USB.
6. Tạo `debug.gdb` theo `apps/01_fft/debug.gdb`: breakpoint ở một hàm báo kết quả riêng, kết thúc bằng `monitor reset run`, `disconnect`, `quit`.
7. Chạy skill `esp-run` để xác nhận. Cập nhật dòng "Log đạt" trong `CLAUDE.md`.
