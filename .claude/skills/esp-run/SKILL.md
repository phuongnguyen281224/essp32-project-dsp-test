---
name: esp-run
description: Build, nạp và đọc log một app ESP32-S3 trong apps/, rồi kiểm tra PASS/FAIL. Dùng khi cần chạy, kiểm tra hoặc xác nhận code trên board.
---

Từ thư mục gốc, bằng PowerShell (timeout 600000 ms vì build lần đầu lâu):

`pwsh -NoProfile -File .\tools\run.ps1 <app>`

- Chỉ build, không đụng board: thêm `-BuildOnly`. Log dài hơn: `-Seconds 20`. Cổng khác: `-Port COMx`.
- Exit 0: PASS. Exit 1: build, nạp, đọc log lỗi hoặc có FAIL. Exit 2: không thấy PASS (thử tăng `-Seconds`; app có thể chưa in PASS).
- Báo đúng kết quả script in ra. Không nói đạt khi exit khác 0.
- Nạp lỗi: kiểm tra `openocd` còn sót và cổng; nếu vẫn lỗi, nhờ người dùng giữ BOOT, nhấn RESET, thả BOOT.
- Cần xem biến hoặc thanh ghi: `.\tools\debug.ps1 <app>` sau khi đã nạp đúng app đó.
