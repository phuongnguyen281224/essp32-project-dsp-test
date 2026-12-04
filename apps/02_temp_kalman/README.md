# Lọc nhiệt độ trong chip: trung bình trượt và Kalman

## Chạy (PowerShell, từ thư mục gốc dự án)
```powershell
. .\tools\env.ps1
cd apps\02_temp_kalman
idf.py build
idf.py -p COM3 flash
py -3.11 ..\..\tools\readlog.py COM3 45
..\..\tools\debug.ps1 02_temp_kalman
```
CPU1 bận 30 giây rồi nghỉ 30 giây để chip ấm lên và nguội đi. LED: xanh lá là nhiệt lúc khởi động, ngả đỏ khi nóng hơn, ngả xanh dương khi nguội hơn (tối đa ở ±4 °C).

## Tín hiệu có gì đáng lọc?
- Driver chỉ trả giá trị cách nhau 1 °C (40.8, 41.8, 42.8...), nên nhiễu chính là **lượng tử hóa**: nhiệt thật 41.3 °C vẫn bị làm tròn. Coi sai số này rải đều trong một nấc rộng Δ thì phương sai là Δ²/12 ≈ 0.083.
- Bộ lọc không tạo ra thông tin mới. Khi giá trị thô đứng yên một nấc, cả hai bộ lọc cũng đứng yên.
- Cảm biến này hợp để xem **thay đổi**, không phải nhiệt kế chính xác tuyệt đối, và đo nhiệt của chip chứ không phải của phòng.

## Trung bình trượt (FIR)
Kết quả là trung bình 16 mẫu gần nhất. Với nhiễu ngẫu nhiên, độ lệch chuẩn giảm √16 = 4 lần. Cái giá là trễ khoảng (16-1)/2 = 7.5 mẫu, tức 0.75 giây ở 10 mẫu/giây, và phải nhớ 16 số.

## Kalman một chiều (IIR)
Mỗi mẫu làm bốn bước, chỉ nhớ `x` (ước lượng) và `p` (độ bất định):
1. `p += q`: thời gian trôi nên kém chắc chắn hơn.
2. `k = p / (p + r)`: chia lòng tin giữa dự đoán và phép đo.
3. `x += k * (z - x)`: kéo ước lượng về phía phép đo.
4. `p *= 1 - k`: vừa đo xong nên chắc chắn hơn.

`r` là nhiễu phép đo (lấy từ 64 mẫu đầu, không nhỏ hơn 0.083), `q` là mức nhiệt thật được phép trôi. `q/r` lớn thì bám nhanh mà rung, nhỏ thì mượt mà trễ. Ở đây q/r = 0.0157 để K ổn định ở 0.118, lọc nhiễu ngang trung bình 16 mẫu. Khi K đã ổn định, Kalman này chính là bộ lọc trung bình mũ; lợi thế riêng là K tự lớn lúc mới khởi động (0.504 ở mẫu đầu).

## Kết quả đo trên board
Tín hiệu giả lập, nhảy 5 °C với nhiễu std 0.5 °C (một lần chạy, nhiễu ngẫu nhiên nên số thay đổi nhẹ):

| | Sai số RMS (°C) | Số mẫu để đạt 63% bước nhảy |
|---|---|---|
| Thô | 0.493 | - |
| Trung bình trượt 16 | 0.116 | 11 |
| Kalman | 0.117 | 9 |

Hai cách lọc nhiễu ngang nhau. Kalman phản ứng ban đầu nhanh hơn và tốn ít bộ nhớ hơn, nhưng đuôi kéo dài hơn. Trung bình trượt thì dừng hẳn sau 16 mẫu.

## Xem bằng GDB
`debug.gdb` dừng ở `report()` rồi in `g_temp`, `g_kalman`, `g_avg`, và thanh ghi `SENS.sar_tctrl` (0x60008850). Các bit cần xem: `tsens_power_up` = 1 là cảm biến đang bật, `tsens_out` là mã thô 8 bit.
