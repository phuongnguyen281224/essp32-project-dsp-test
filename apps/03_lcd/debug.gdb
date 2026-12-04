# Dừng ở report_result rồi in thời gian gửi khung và thanh ghi GPIO. Chạy: tools/debug.ps1 03_lcd.
set pagination off
set confirm off
set remotetimeout 20
target extended-remote :3333
monitor reset halt
maintenance flush register-cache
thbreak report_result
continue
echo \n== backtrace ==\n
bt
echo \n== g_frame_us, diem anh (120,120) ==\n
print g_frame_us
x/1xh &s_frame[120 * 240 + 120]
echo \n== GPIO_OUT, GPIO_ENABLE, FUNC_OUT_SEL cua 17 (SCL) va 16 (SDA) ==\n
x/1xw 0x60004004
x/1xw 0x60004020
x/1xw 0x60004598
x/1xw 0x60004594
monitor reset run
disconnect
quit
