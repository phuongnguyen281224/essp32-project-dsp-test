# DSP trên ESP32-S3

Học DSP (âm thanh, cảm biến) bằng C thuần với ESP-IDF. Trả lời bằng tiếng Việt. Không đẩy code lên đâu nếu chưa được yêu cầu.

## Phần cứng (đã đọc từ board)
- ESP32-S3 rev v0.2, flash 16 MB, PSRAM 8 MB. Cổng USB native `COM3` (VID 303A, PID 1001), driver WinUSB có sẵn.
- LED RGB: GPIO48, người dùng đã xác nhận LED đổi đúng 3 màu.
- Màn hình IPS 240x240 7 chân (không CS, SPI mode 3), dùng driver ST7789, dây đọc từ video: SCL 17, SDA 16, RES 15, DC 7, VCC và BLK đang ở 3V3 (code vẫn bật GPIO6), GND ở GND (theo ảnh 2026-12-03). Board YD-ESP32-23. Người dùng đã xác nhận màn chạy.
- Chưa có micro I2S, chỉ có linh kiện kit Arduino cơ bản.

## Cấu trúc
- `apps/NN_ten/`: mỗi bài một dự án ESP-IDF độc lập, có `debug.gdb` riêng.
- `components/`: phần dùng chung. `dsp_filters` là C thuần, không gọi phần cứng. `board` giữ chân GPIO, LED và màn hình. Apps dùng components, không ngược lại.
- `sdkconfig.common`: cấu hình chung. `sdkconfig.defaults` của app chỉ chứa target và phần riêng của app.
- `tools/`: `env.ps1`, `debug.ps1`, `readlog.py`.
- Bài mới: sao chép `CMakeLists.txt` và `sdkconfig.defaults` của một app, đổi tên project.

## Lệnh (PowerShell)
Mỗi shell mới, ở thư mục gốc: `. .\tools\env.ps1` (ESP-IDF v5.5.6 ở `E:\esp\esp-idf`, công cụ ở `E:\esp\tools`), rồi `cd apps\01_fft`.
- Build: `idf.py build`
- Nạp: `idf.py -p COM3 flash`
- Đọc log có thời hạn: `py -3.11 ..\..\tools\readlog.py COM3 9`. Không dùng `idf.py monitor` từ agent vì lệnh đó không tự thoát.
- Debug: `..\..\tools\debug.ps1 01_fft [kịch_bản.gdb]`. Tự chạy OpenOCD và GDB, tự dừng sau 90 giây.

## Lưu ý
- Thư mục dự án có khoảng trắng. Build, nạp và debug đã chạy được, nhưng ESP-IDF không cam kết hỗ trợ. Nếu gặp lỗi đường dẫn lạ, nghi ngờ điều này trước. `subst` không giúp vì CMake vẫn dùng đường dẫn thật.
- Sửa cấu hình mặc định thì xóa `sdkconfig` của app rồi build lại.
- `debug.ps1` reset chip và để chương trình chạy tiếp khi xong. App đã nạp phải trùng app debug, nếu không breakpoint sẽ không khớp và GDB treo tới hết giờ.
- Cổng kẹt: kiểm tra tiến trình `openocd` còn sót. Nạp không được: giữ BOOT, nhấn RESET, thả BOOT, nạp lại.
- Log đạt: `01_fft` in `PASS` cho 440, 1000, 3000 Hz (440 Hz ra đỉnh 437.5 Hz là đúng, mỗi bin rộng 15.625 Hz). `02_temp_kalman` in `SIM PASS`. `03_lcd` in `PASS` (cần `-Seconds 30`), chỉ chứng minh SPI gửi xong, hình phải nhìn bằng mắt. `04_sticker` in `PASS` (cần `-Seconds 18`) khi đạt từ 15 khung/giây.
