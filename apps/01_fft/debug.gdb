# Dừng ở report_result rồi in biến, bộ nhớ, thanh ghi CPU và ngoại vi. Chạy: tools/debug.ps1 01_fft.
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
echo \n== g_result ==\n
print g_result
echo \n== s_fft quanh bin dinh ==\n
print g_result.peak_bin
x/8fw &s_fft[2 * (g_result.peak_bin - 1)]
echo \n== thanh ghi CPU ==\n
info registers pc ps a0 a1 a2 sar
echo \n== GPIO_ENABLE_REG, GPIO_ENABLE1_REG, GPIO48 FUNC_OUT_SEL ==\n
x/1xw 0x60004020
x/1xw 0x6000402C
x/1xw 0x60004614
monitor reset run
disconnect
quit
