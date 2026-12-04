# Chạy và gỡ lỗi

Mọi lệnh chạy bằng PowerShell 7 (`pwsh`) ở thư mục gốc dự án. Board cắm ở `COM3`.

## Cách nhanh: một lệnh
```powershell
pwsh -NoProfile -File .\tools\run.ps1 01_fft
pwsh -NoProfile -File .\tools\run.ps1 02_temp_kalman
pwsh -NoProfile -File .\tools\run.ps1 03_lcd -Seconds 30
pwsh -NoProfile -File .\tools\run.ps1 04_sticker -Seconds 18
```

Script lần lượt build, nạp, đọc log rồi tìm `PASS`/`FAIL`. Thêm `-BuildOnly` để chỉ build, `-Port COMx` để đổi cổng.

| Mã thoát | Nghĩa |
|---|---|
| 0 | Thấy PASS, không có FAIL |
| 1 | Build, nạp hoặc đọc log lỗi, hoặc có FAIL |
| 2 | Không thấy PASS: thử tăng `-Seconds` |

## Từng bước, để hiểu script làm gì
```powershell
. .\tools\env.ps1                              # nạp môi trường, mỗi shell mới làm một lần
cd apps\01_fft
idf.py build                                   # biên dịch
idf.py -p COM3 flash                           # nạp lên board
py -3.11 ..\..\tools\readlog.py COM3 9         # đọc log 9 giây rồi thoát
```
Dấu chấm đầu dòng `. .\tools\env.ps1` là bắt buộc, nếu thiếu thì biến môi trường mất khi script kết thúc.

## Debug
Nạp đúng app trước, rồi:
```powershell
pwsh -NoProfile -File .\tools\debug.ps1 01_fft
```
OpenOCD nói chuyện với chip qua USB, GDB đọc `debug.gdb` của app: dừng ở hàm báo kết quả, in biến và thanh ghi, rồi cho chip chạy lại. Tự dừng sau 90 giây.

## Đọc log thế nào?
| App | Dòng đạt | Lưu ý |
|---|---|---|
| `01_fft` | `PASS step=... peak=437.5Hz` | Lần lượt 440, 1000, 3000 Hz |
| `02_temp_kalman` | `SIM PASS rmse ...` | Các dòng `n=... raw=... kal=...` sau đó là dữ liệu thật |
| `03_lcd` | `PASS: SPI gửi xong một khung` | Không chứng minh hình đúng |
| `04_sticker` | `PASS: 21 khung/giây` | Đạt khi từ 15 khung/giây |

## Lỗi hay gặp
| Triệu chứng | Làm gì |
|---|---|
| `idf.py` không được nhận ra | Chưa chạy `. .\tools\env.ps1` |
| Không nạp được | Giữ BOOT, nhấn RESET, thả BOOT, nạp lại |
| Cổng COM kẹt | Đóng chương trình đang mở cổng, tắt tiến trình `openocd` còn sót |
| Debug chạy đến hết giờ | App trên board khác app đang debug |
| Sửa `sdkconfig.defaults` mà không ăn | Xóa file `sdkconfig` của app rồi build lại |
| `readlog.py` báo `UnicodeEncodeError` | Chạy `. .\tools\env.ps1` trước (đặt `PYTHONUTF8=1`) |
| Lỗi đường dẫn lạ | Nghi ngờ khoảng trắng trong `New folder` trước tiên |
| Màn hình tối mà log PASS | Kiểm tra nguồn và GND. Dây: SCL 17, SDA 16, RES 15, DC 7, VCC và BLK vào 3V3 |
