# DSP trên ESP32-S3

Dự án học DSP bằng C thuần với ESP-IDF. Trả lời bằng tiếng Việt, ưu tiên giải thích "vì sao".

Trước khi sửa code hoặc chạy lệnh, đọc:

- `docs/05-huong-dan-cho-ai.md`: quy tắc và phong cách code.
- `CLAUDE.md`: phần cứng, dây nối, lệnh. Áp dụng cho mọi AI.

Khi người dùng hỏi về kiến thức hoặc cấu trúc, xem `docs/README.md`.

## Quy tắc tối thiểu

- Không commit, push, publish nếu chưa được yêu cầu. Hỏi trước khi cài phần mềm.
- Không chạy `idf.py monitor` (không tự thoát). Dùng `pwsh -NoProfile -File .\tools\run.ps1 <app>`.
- Không báo đạt khi `run.ps1` trả mã khác 0.
- Chỉ một phiên dùng `COM3` tại một thời điểm.
- Không sửa `build/`, `managed_components/`, `sdkconfig`, `dependencies.lock`.
- `apps` dùng `components`, không ngược lại.
- Giữ nguyên `managed_components` riêng trong từng app, không gộp (người dùng đã quyết định).
- Khi cùng người dùng tìm hiểu, phân tích hoặc tra cứu, trình bày kết quả thành file HTML trực quan, dễ đọc trong `understand/`.
