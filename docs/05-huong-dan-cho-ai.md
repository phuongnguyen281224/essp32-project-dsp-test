# Hướng dẫn cho AI (Antigravity và các agent khác)

Đọc file này trước khi sửa dự án. Cần chi tiết thì đọc [01-ban-do-du-an.md](01-ban-do-du-an.md) và [../CLAUDE.md](../CLAUDE.md). Nếu tài liệu lệch với code, tin code và báo người dùng. Nếu lệch về phần cứng, theo `CLAUDE.md`.

## Bối cảnh
- Mục tiêu là **học** DSP. Giải thích "vì sao" và để người dùng tự làm bài tập, đừng đưa đáp án ngay.
- Trả lời bằng tiếng Việt.
- ESP32-S3, flash 16 MB, PSRAM 8 MB, C thuần, ESP-IDF v5.5.6 ở `E:\esp\esp-idf`.
- Có: LED RGB GPIO48, màn ST7789 240x240, cảm biến nhiệt trong chip. **Không có micro I2S.**
- Windows, PowerShell 7, cổng `COM3`.

## Quy tắc
1. Không push, publish hay commit nếu chưa được yêu cầu. Hỏi trước khi cài phần mềm.
2. Không chạy `idf.py monitor`: lệnh không tự thoát và làm treo agent. Dùng `tools/run.ps1` hoặc `tools/readlog.py`. Hook chặn trong `.claude/` chỉ có tác dụng với Claude Code.
3. `apps` dùng `components`, không ngược lại. `dsp_filters` là C thuần, không include header ESP-IDF.
4. Số chân GPIO chỉ khai báo trong `components/board`.
5. Không sửa `build/`, `managed_components/`, `sdkconfig`, `dependencies.lock`. Không đọc chúng trừ khi đang điều tra lỗi build.
6. Chỉ sửa phần được yêu cầu, giữ phong cách hiện có.
7. Không báo đạt khi `run.ps1` trả mã khác 0. `PASS` của `03_lcd` và `04_sticker` không chứng minh hình trên màn đúng: hãy hỏi người dùng.
8. Nạp và debug chạm vào board thật và thay app đang có trên đó. Không chạy hai phiên dùng COM3 cùng lúc, kể cả từ hai AI khác nhau.

## Phong cách code
- `s_` biến static của file, `g_` biến toàn cục để xem bằng GDB, `_t` kiểu dữ liệu, hằng `UPPER_SNAKE`.
- Comment tiếng Việt, giải thích lý do chứ không diễn lại code.
- Lỗi: driver trả `esp_err_t` (`ESP_RETURN_ON_ERROR`), app dùng `ESP_ERROR_CHECK`. Riêng `board_led` tự kiểm tra bên trong.
- Hàm báo kết quả đặt `noinline` để làm điểm breakpoint.

## Thêm bài mới
1. `apps/NN_ten`, NN là số kế tiếp, tên chữ thường không dấu.
2. Sao chép `CMakeLists.txt` và `sdkconfig.defaults` từ `apps/01_fft`, đổi `project(...)`.
3. Tạo `main/CMakeLists.txt`, `main/main.c`, `debug.gdb`. Thêm `main/idf_component.yml` nếu cần thư viện ngoài.
4. Thử thuật toán bằng tín hiệu biết trước đáp án, in `PASS` hoặc `FAIL`. Nếu chỉ in một lần, chờ 1500 ms trước khi in.
5. Chạy `pwsh -NoProfile -File .\tools\run.ps1 NN_ten`.
6. Cập nhật "Log đạt" trong `CLAUDE.md` và các bảng trong `docs/`.

## Điểm vào nhanh
| Muốn sửa | Mở |
|---|---|
| Thuật toán lọc | `components/dsp_filters/filters.c`, `include/filters.h` |
| FFT | `apps/01_fft/main/main.c` |
| Mô phỏng, hiệu chuẩn, Kalman | `apps/02_temp_kalman/main/main.c` |
| Dây hoặc tốc độ SPI màn hình | `components/board/board_lcd.c` |
| Kích thước màn, đổi màu | `components/board/include/board_lcd.h` |
| Hình và chuyển động | `apps/04_sticker/main/sticker.c` |
| Cấu hình chung | `sdkconfig.common` |
