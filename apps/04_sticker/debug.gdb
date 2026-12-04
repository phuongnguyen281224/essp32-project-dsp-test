# Dừng ở report_result rồi in tốc độ vẽ. Chạy: tools/debug.ps1 04_sticker.
set pagination off
set confirm off
set remotetimeout 20
target extended-remote :3333
monitor reset halt
maintenance flush register-cache
thbreak report_result
continue
bt
print g_fps
print g_render_us
monitor reset run
disconnect
quit
