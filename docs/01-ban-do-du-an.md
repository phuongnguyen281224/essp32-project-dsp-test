# Bản đồ dự án

## Cấu trúc và mục đích

```text
dsp-test/
├── apps/                  mỗi bài là một chương trình độc lập, nạp riêng lên board
│   ├── 01_fft/            tìm tần số của sóng sin bằng FFT
│   ├── 02_temp_kalman/    lọc nhiệt độ: trung bình trượt và Kalman
│   ├── 03_lcd/            kiểm tra màn hình ST7789
│   └── 04_sticker/        hoạt hình 2 bộ đệm, tối ưu tốc độ
├── components/            code dùng chung cho các bài
│   ├── dsp_filters/       thuật toán: C thuần, không biết phần cứng là gì
│   └── board/             phần cứng: số chân GPIO, LED, màn hình
├── tools/                 lệnh build, nạp, đọc log, debug
├── docs/                  tài liệu bạn đang đọc
├── .claude/               cấu hình riêng cho Claude Code
├── CLAUDE.md              ghi chú và quy tắc của dự án
├── sdkconfig.common       cấu hình chung của mọi bài
└── .gitignore             những thứ không đưa vào git
```

## Vì sao chia như vậy?

```text
apps ──dùng──> components/dsp_filters   (toán)
     ──dùng──> components/board         (chân, LED, màn hình) ──> ESP-IDF ──> chip
```

Mũi tên chỉ đi một chiều: `components` không bao giờ gọi ngược `apps`.

| Quyết định | Lợi ích |
|---|---|
| Mỗi bài một app riêng | Sửa hay làm hỏng một bài không ảnh hưởng bài khác. Mỗi lần chỉ nạp được một app lên board |
| Tách toán khỏi phần cứng | `filters.c` có thể biên dịch và thử trên máy tính, và dùng lại cho cảm biến khác |
| Gom số chân vào `board` | Đổi dây màn hình chỉ sửa một chỗ: đầu file [board_lcd.c](../components/board/board_lcd.c) |
| `sdkconfig.common` + `sdkconfig.defaults` | Phần chung viết một lần, mỗi bài chỉ ghi phần khác biệt |
| Đánh số `NN_` | Thứ tự các bài rõ ràng |
| Mỗi bài tự in `PASS`/`FAIL` | Biết code đúng nhờ số liệu, không nhờ cảm giác |

`03_lcd` và `04_sticker` không dùng `dsp_filters`. Chúng dạy phần nhúng (SPI, DMA, tối ưu), không phải lý thuyết DSP. `01_fft` cũng không dùng: nó gọi thư viện ESP-DSP.

## Nên đọc file nào?

### Nhóm A: đọc kỹ, hiểu từng dòng
| File | Học được gì |
|---|---|
| [components/dsp_filters/include/filters.h](../components/dsp_filters/include/filters.h) | Bộ lọc phải nhớ những gì (trạng thái) |
| [components/dsp_filters/filters.c](../components/dsp_filters/filters.c) | Trung bình trượt, Kalman một chiều |
| [apps/01_fft/main/main.c](../apps/01_fft/main/main.c) | Lấy mẫu, cửa sổ Hann, FFT, bin |
| [apps/02_temp_kalman/main/main.c](../apps/02_temp_kalman/main/main.c) | Nhiễu, RMSE, chọn Q và R, chu kỳ lấy mẫu đều, FreeRTOS |
| [apps/02_temp_kalman/README.md](../apps/02_temp_kalman/README.md) | Lý thuyết và kết quả đo của bài 02 |

### Nhóm B: đọc để hiểu ý chính
| File | Học được gì |
|---|---|
| [components/board/board_led.c](../components/board/board_led.c) | Ví dụ driver nhỏ nhất: 21 dòng |
| [components/board/board_lcd.c](../components/board/board_lcd.c) | SPI, DMA, ngắt, semaphore |
| [components/board/include/board_lcd.h](../components/board/include/board_lcd.h) | Màu RGB565 và thứ tự byte |
| [apps/03_lcd/main/main.c](../apps/03_lcd/main/main.c) | Bộ đệm khung hình, đo thời gian truyền |
| [apps/04_sticker/main/main.c](../apps/04_sticker/main/main.c) | Hai bộ đệm: vẽ và gửi song song |
| `apps/*/debug.gdb` | Cách xem biến và thanh ghi khi chip đang dừng |

### Nhóm C: chỉ xem khi cần
| File | Khi nào cần |
|---|---|
| `apps/*/CMakeLists.txt`, `apps/*/main/CMakeLists.txt` | Thêm file `.c` hoặc component (`PRIV_REQUIRES`) |
| `idf_component.yml` | Thêm thư viện ngoài, ví dụ `esp-dsp` |
| `sdkconfig.common`, `sdkconfig.defaults` | Đổi tần số CPU, dung lượng flash, mức tối ưu |
| `tools/*.ps1`, `tools/readlog.py` | Script hỏng, hoặc muốn biết nó làm gì |
| [apps/04_sticker/main/sticker.c](../apps/04_sticker/main/sticker.c) | Thích đồ họa. Phần lớn là tọa độ chú mèo, không phải DSP |
| `CLAUDE.md` | Tra dây nối, lệnh, lưu ý phần cứng |

### Nhóm D: bỏ qua
| File hoặc thư mục | Lý do |
|---|---|
| `apps/*/build/` | Kết quả biên dịch, tự sinh, xóa được |
| `apps/*/managed_components/` | Thư viện tải về. Có thể tò mò đọc ESP-DSP, nhưng **đừng sửa** vì sửa xong dễ mất |
| `apps/*/sdkconfig` | Khoảng 2500 dòng tự sinh. Muốn đổi thì sửa `sdkconfig.defaults` |
| `apps/*/dependencies.lock` | Phiên bản thư viện đã chọn, tự sinh. Không sửa tay, nhưng đừng xóa |
| `apps/04_sticker/preview.gif` | Ảnh xem trước, không tham gia build |
| `.claude/` | Hook và skill cho Claude Code, không ảnh hưởng firmware |

Mẹo: thấy `build`, `managed_components`, `.lock` hay `sdkconfig` (không có đuôi) thì lướt qua. Thấy `main.c`, `filters.*`, `board_*` thì dừng lại đọc.

## Một app gồm những gì?

```text
apps/02_temp_kalman/
├── CMakeLists.txt        tên project, trỏ tới components/ và sdkconfig chung
├── sdkconfig.defaults    chip đích và cấu hình riêng của bài
├── debug.gdb             kịch bản debug
└── main/
    ├── CMakeLists.txt    danh sách file .c và component cần dùng
    └── main.c            app_main(): chương trình bắt đầu ở đây
```

Trình tự từ code đến board:

```text
CMakeLists + sdkconfig + *.c ──idf.py build──> build/*.elf (debug), *.bin (nạp)
*.bin ──idf.py flash──> board ──> app_main() ──> log qua USB ──> readlog.py
```
