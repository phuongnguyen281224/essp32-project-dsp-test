# Giải thích từng bài

Mở file code bên cạnh khi đọc. Làm bài tập xong thì trả code về như cũ.

## `dsp_filters`: hai bộ lọc
Code: [filters.c](../components/dsp_filters/filters.c)

**Trung bình trượt.** Giữ 16 mẫu trong bộ đệm vòng: `next` là ô sẽ ghi đè, quay về 0 sau ô 15. `count` giúp 15 mẫu đầu chia đúng số mẫu đang có. Khi đã đầy, code cộng lại từ đầu mỗi lần để sai số làm tròn của `float` không tích lũy.

**Kalman một chiều.** Chỉ nhớ ước lượng `x` và độ bất định `p`:

```text
p = p + q              thời gian trôi, kém chắc chắn hơn
k = p / (p + r)        nên tin phép đo bao nhiêu phần
x = x + k * (z - x)    kéo ước lượng về phía phép đo z
p = p * (1 - k)        vừa đo xong, chắc chắn hơn
```

Ví dụ: `x = 20`, đo được `z = 24`, `k = 0.25` thì `x = 20 + 0.25 * 4 = 21`.

## `01_fft`: tìm tần số
Code: [main.c](../apps/01_fft/main/main.c)

```text
sóng sin ──> nhân cửa sổ Hann ──> FFT ──> đảo bit ──> tìm bin lớn nhất ──> đổi ra Hz ──> PASS?
```

| Khái niệm | Con số trong bài |
|---|---|
| Tần số lấy mẫu | 16000 mẫu/giây |
| Nyquist | 8000 Hz, tần số từ đây trở lên bị gập xuống thấp hơn |
| Cỡ FFT | 1024 mẫu, tức 64 ms tín hiệu |
| Độ rộng bin | 16000 / 1024 = 15.625 Hz |

- 440 / 15.625 = 28.16, nên đỉnh nằm ở bin 28, là 437.5 Hz. 1000 Hz và 3000 Hz rơi đúng bin 64 và 192.
- `s_fft` dài gấp đôi vì mỗi phần tử là số phức: phần thực và phần ảo xen kẽ.
- Chỉ dò nửa đầu vì phổ của tín hiệu thực đối xứng. Bin 0 (thành phần một chiều) bị bỏ qua.
- Năng lượng = re² + im². Không cần căn bậc hai khi chỉ so sánh.
- FFT kiểu này trả kết quả bị xáo thứ tự, `dsps_bit_rev_fc32` sắp lại.
- Tín hiệu do phần mềm tạo ra. Bài này **chưa** đo âm thanh thật.

**Bài tập** (đoán trước khi chạy)
1. Đổi 440 thành 1500 Hz. Đỉnh ở bin nào? *(96, vừa khít)*
2. Đổi 440 thành 9000 Hz. *(Đỉnh ở 7000 Hz và in FAIL: đó là chồng phổ)*
3. Bỏ cửa sổ: thay `sample * s_window[i]` bằng `sample`, rồi chạy `debug.ps1 01_fft` để so các bin cạnh đỉnh. Với 440 Hz, cửa sổ chữ nhật làm năng lượng rò ra xa hơn. Đỉnh chính thì gần như không đổi.
4. Đổi `FFT_SIZE` thành 2048. *(Bin còn 7.8125 Hz, nhưng phải gom 128 ms tín hiệu)*

## `02_temp_kalman`: lọc và đánh giá
Code: [main.c](../apps/02_temp_kalman/main/main.c). Lý thuyết và số đo: [README.md](../apps/02_temp_kalman/README.md)

```text
khởi động ──> run_simulation: tín hiệu biết trước, in SIM PASS/FAIL
          ──> calibrate: đo 64 mẫu để chọn R
          ──> mỗi 100 ms: đọc cảm biến ──> 2 bộ lọc ──> LED ──> log mỗi 10 mẫu
CPU1: heater_task làm chip nóng 30 giây, nghỉ 30 giây
```

| Hàm | Vai trò |
|---|---|
| `gaussian` | Tạo nhiễu chuẩn bằng công thức Box-Muller |
| `score_sample` | Gom sai số lúc ổn định, và đếm số mẫu để đạt 63% bước nhảy |
| `calibrate` | Tính trung bình và phương sai theo từng mẫu (thuật toán Welford) |
| `show_temp` | Đổi độ lệch nhiệt thành màu LED |

- `vTaskDelayUntil` giữ chu kỳ 100 ms tính cả thời gian xử lý. `vTaskDelay` thì cộng thêm thời gian xử lý vào mỗi vòng, làm chu kỳ bị trôi.
- Lượng tử hóa 1 °C có phương sai 1/12 ≈ 0.083, nên R không được nhỏ hơn mức này.
- Q/R = 0.0157 cho K ổn định ≈ 0.118. Phương sai nhiễu còn K/(2−K) ≈ 1/16, ngang trung bình 16 mẫu, nên so sánh mới công bằng.
- `sdkconfig.defaults` tắt kiểm tra watchdog của task idle trên CPU1, vì `heater_task` cố ý chiếm CPU đó.

**Bài tập**
1. Tăng `Q_OVER_R` 10 lần, rồi giảm 10 lần. Xem `rmse` và `rise63` của `kal` đổi thế nào.
2. Đổi `MOVING_AVG_SIZE` thành 4. *(`rmse` của `avg` khoảng gấp đôi, nhưng phản ứng nhanh hơn. Có thể FAIL vì ngưỡng là nửa `rmse` thô)*
3. Tăng `SIM_NOISE_STD` lên 1.0 và quan sát cả ba `rmse`.

## `03_lcd`: đưa dữ liệu ra ngoại vi
Code: [main.c](../apps/03_lcd/main/main.c), driver [board_lcd.c](../components/board/board_lcd.c)

- Một khung = 240 × 240 × 2 byte = 115200 byte. Ở 20 MHz mất 115200 × 8 / 20000000 ≈ 46.1 ms.
- RGB565: 5 bit đỏ, 6 bit xanh lá, 5 bit xanh dương. `board_lcd_rgb` đảo byte vì màn nhận byte cao trước.
- Bộ đệm cấp bằng `MALLOC_CAP_DMA` để phần cứng DMA đọc được.
- Gửi xong, ngắt gọi `on_frame_done` nhả semaphore, đánh thức `board_lcd_wait_frame`. Trong lúc chờ CPU rảnh cho việc khác.
- `PASS` chỉ chứng minh SPI gửi xong đúng thời gian. Hình đúng hay không phải nhìn bằng mắt.

**Bài tập**
1. Bỏ bước đảo byte trong `board_lcd_rgb`. Đoán màu đỏ thành màu gì. *(0xF800 thành 0x00F8: xanh lá pha xanh dương)*
2. Tính số khung/giây tối đa ở 20 MHz. *(khoảng 21.7)*

## `04_sticker`: làm hai việc cùng lúc
Code: [main.c](../apps/04_sticker/main/main.c), phần vẽ [sticker.c](../apps/04_sticker/main/sticker.c)

```text
vẽ rồi gửi lần lượt:   37 + 46 = 83 ms một khung  ->  khoảng 12 khung/giây
vẽ và gửi song song:   max(37, 46) = 46 ms        ->  khoảng 21 khung/giây
```

Hai con số 37 ms và 21 khung/giây là số đo trên board. Giờ SPI là nút cổ chai, nên vẽ nhanh hơn nữa cũng không tăng khung/giây.

Trong `sticker.c` chỉ cần xem `ellipse`: khử răng cưa bằng độ trong suốt ở viền, và chỉ tính căn bậc hai ở viền để tiết kiệm thời gian. Tọa độ con mèo thì lướt qua.

**Bài tập**
1. Đổi `BOUNCE_HZ`, `BLINK_PERIOD_S` và nhìn màn hình.
2. Xóa dòng `-O2` trong `main/CMakeLists.txt`, đo lại `g_render_us`. So với mức tối ưu debug mặc định.
