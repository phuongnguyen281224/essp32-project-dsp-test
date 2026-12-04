# Lộ trình học

Nguyên tắc: **đoán trước, chạy, so sánh, rồi giải thích**. Chỉ sang bước sau khi trả lời được phần "Tự kiểm tra" mà không nhìn code.

Giả định: bạn đã viết được C cơ bản. Nếu chưa, bắt đầu từ bước 0.

## Bước 0. C vừa đủ để đọc dự án
Cần biết: `struct`, con trỏ, mảng, `static`, `const`, `#define`, file `.h` và `.c`, số nguyên cỡ cố định (`uint16_t`), phép bit (`&`, `|`, `<<`).

Gặp trong code:
- `kalman_t *f` và `f->x`: hàm sửa trạng thái do bên gọi giữ.
- `volatile`: trình biên dịch phải đọc/ghi biến thật mỗi lần, nên GDB thấy đúng giá trị.
- `noinline`: giữ hàm riêng để đặt breakpoint.
- `s_` là biến `static` trong file, `g_` là biến toàn cục. Đây là quy ước đặt tên.

**Tự kiểm tra:** vì sao `kalman_update` nhận con trỏ `kalman_t *` chứ không nhận `kalman_t`?

## Bước 1. Chạy được một bài
Làm theo [04-chay-va-go-loi.md](04-chay-va-go-loi.md) với `01_fft`. Đừng sửa gì. Cần thấy `PASS` và LED đổi 3 màu.

**Tự kiểm tra:** chỉ ra trong `main.c` dòng nào in ra chữ `PASS`, và điều kiện nào quyết định nó.

## Bước 2. Lọc tín hiệu: `filters.c`
Học trước FFT vì chỉ cần cộng, trừ, nhân, chia. Tính tay trung bình trượt cho 3 mẫu `10, 20, 30` (kết quả lần lượt 10, 15, 20).

Khái niệm: mẫu, nhiễu, trễ, trạng thái, FIR và IIR.

**Tự kiểm tra:** lọc mượt hơn thì mất gì?

## Bước 3. Lấy mẫu và FFT: bài `01_fft`
Khái niệm theo thứ tự: tần số lấy mẫu, Nyquist, chồng phổ (aliasing), bin, rò phổ (leakage), cửa sổ Hann.

**Tự kiểm tra:** vì sao 440 Hz cho đỉnh 437.5 Hz mà vẫn đúng? Vì sao 9000 Hz không đo được ở 16 kHz?

## Bước 4. Dữ liệu thật và đánh giá: bài `02_temp_kalman`
Khái niệm: lượng tử hóa, phương sai, RMSE, đáp ứng bước nhảy, Q và R.

Điểm quan trọng nhất của bài: **thử bằng tín hiệu giả lập trước**, vì chỉ khi biết giá trị thật mới tính được sai số.

**Tự kiểm tra:** tăng `Q_OVER_R` 10 lần thì đường Kalman thay đổi thế nào? Vì sao không tính được RMSE trên nhiệt độ thật?

## Bước 5. Hệ nhúng: `02` (phần còn lại), `03_lcd`, `04_sticker`
Khái niệm: task FreeRTOS, `vTaskDelay` và `vTaskDelayUntil`, SPI, DMA, ngắt, semaphore, bộ đệm kép.

DSP thời gian thực cần chính những thứ này: DMA thu mẫu vào bộ đệm này trong khi CPU xử lý bộ đệm kia, giống hệt cách `04_sticker` vẽ và gửi khung hình.

**Tự kiểm tra:** vì sao không được sửa bộ đệm khi DMA chưa gửi xong?

## Bước 6. Tự làm bài mới
Các hướng dưới đây không cần mua thêm linh kiện:
1. Vẽ phổ FFT lên màn hình (ghép `01` và `03`).
2. Viết bộ lọc thông thấp IIR bậc một vào `dsp_filters`, so với trung bình trượt.
3. Vẽ ba đường thô, trung bình, Kalman của bài `02` lên màn hình.

Xử lý âm thanh thật cần thêm micro I2S, hiện chưa có.

## Bảng tiến độ
- [ ] 0. Đọc được cú pháp C trong `filters.c`
- [ ] 1. Chạy `01_fft` ra PASS
- [ ] 2. Giải thích được `filters.c`
- [ ] 3. Giải thích được bài 01, làm xong bài tập
- [ ] 4. Giải thích được bài 02, làm xong bài tập
- [ ] 5. Giải thích được DMA và bộ đệm kép
- [ ] 6. Tự viết được một bài mới có PASS/FAIL
