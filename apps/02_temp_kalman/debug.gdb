set pagination off
set confirm off
set remotetimeout 20
target extended-remote :3333
monitor reset halt
maintenance flush register-cache
thbreak report
continue
# report() lần 3 (n=20): bộ lọc đã ổn định
hbreak report
ignore 2 1
continue
echo \n== backtrace ==\n
bt
echo \n== g_temp ==\n
print g_temp
echo \n== Kalman ==\n
print g_kalman
echo \n== trung binh truot ==\n
print g_avg
echo \n== kiem tra K = p_du_doan / (p_du_doan + r) ==\n
print g_kalman.p / (1 - g_kalman.k) / (g_kalman.p / (1 - g_kalman.k) + g_kalman.r)
echo \n== thanh ghi cam bien (0x60008850) ==\n
print/x &SENS.sar_tctrl
print/x SENS.sar_tctrl
print/x SENS.sar_tctrl2
echo \n== chot gia tri tho: bat dump_out, doc, tat ==\n
set SENS.sar_tctrl.tsens_dump_out = 1
print/x SENS.sar_tctrl.tsens_ready
print/d SENS.sar_tctrl.tsens_out
set SENS.sar_tctrl.tsens_dump_out = 0
print g_temp.raw
monitor reset run
disconnect
quit
