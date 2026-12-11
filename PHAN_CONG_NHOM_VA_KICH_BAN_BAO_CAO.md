# BẢNG PHÂN CÔNG CÔNG VIỆC NHÓM 3 NGƯỜI & KỊCH BẢN BÁO CÁO ĐỒ ÁN
**Đề tài:** *Implement and Demo for Semaphores in IPC (SyncGate — POSIX IPC Concurrent Ticket Booking System)*

---

## 1. BẢNG CHIA VIỆC CÂN BẰNG CHO 3 NGƯỜI (CHUẨN BÁO CÁO ĐỒ ÁN)

Bảng phân công đảm bảo cân bằng đồng đều cả **khối lượng code**, **độ khó kỹ thuật (~8/10 đều nhau)**, **số nút bấm Demo (mỗi người 2 nút)** và **phân công rõ 3 Giao diện trong "Tam Giác Giám Sát" (Process Observability Triangle)**:

| Tiêu chí | **Lê Cao Sơn Tiến (TV1 — ~33%, Độ khó 8/10)**<br>*(Hạ tầng IPC, Semaphore Cơ bản & Server TUI)* | **🔥 Trần Viết Đạt (TV2 — ~34%, Độ khó 8.5/10)**<br>*(2 Bài toán Kinh điển Semaphore, Kiểm định & Web Cockpit)* | **Nguyễn Quốc Khánh (TV3 — ~33%, Độ khó 8/10)**<br>*(CTDL Shared Memory, Audit Log & Client TUI)* |
| :--- | :--- | :--- | :--- |
| **Giao diện phụ trách (Tam giác Giám sát)** | **🟢 GIAO DIỆN 1: SERVER TERMINAL (`bin/server`)**<br>*(Khung Box-Drawing, Live HUD Monitor cập nhật tại chỗ bằng `\r`, Final Metrics Report)* | **🟣 GIAO DIỆN 3: WEB PROCESS THEATER & CONTROL COCKPIT (`http://localhost:8080/ui/`)**<br>*(Control Cockpit 6 nút, Process Theater, Seating Map, Permit Slots, Live Audit Stream, Backend `web_server.py`)* | **🔵 GIAO DIỆN 2: CLIENT TERMINAL (`bin/client`)**<br>*(Transaction Feed từng PID màu trạng thái, thanh mini progress, khung báo cáo Invariant & Race Condition Audit trên Terminal)* |
| **2 Nút Demo phụ trách trên bảng** | **Nút 1:** `1. ĐỒNG BỘ (SYNC ON)`<br>**Nút 2:** `2. LỖI RACE CONDITION` | **Nút 3:** `3. READERS-WRITERS`<br>**Nút 4:** `4. CHỐNG DEADLOCK` | **Nút 5:** `5. ƯU TIÊN KHÁCH VIP`<br>**Nút 6:** `DỪNG / RESET` *(+ thanh cấu hình Custom)* |
| **Semaphore & IPC phụ trách** | • POSIX Shared Memory (`shm_open`, `ftruncate`, `mmap`)<br>• **Counting Semaphore (`SEM_GATE`)** & **Binary Semaphore (`SEM_MUTEX`)**<br>• **Chỉ thị nguyên tử CPU (Atomic CAS)** đếm `active_clients` / `max_active` | • **Readers Mutex (`SEM_READERS_MUTEX`)** phối hợp với `SEM_MUTEX` & `SEM_GATE`<br>• **`safe_sem_timedwait()`** (`CLOCK_REALTIME`, xử lý `EINTR`, `ETIMEDOUT`) & **Rollback Permit** | • **Log Mutex (`SEM_LOG`)** bảo vệ `Circular Buffer`<br>• **Consistent Snapshot** (`capture_consistent_snapshot`) & xuất file `state.json` nguyên tử (`rename`) |
| **Phần thuật toán / ăn điểm riêng** | • Giải thích lỗi **TOCTOU / Race Condition** mức CPU<br>• **Graceful Shutdown & Drain** (bắt `SIGINT/SIGTERM`, chờ worker rút khỏi cổng rồi mới `unlink`)<br>• Kiểm thử không rò rỉ bộ nhớ bằng **Valgrind** | • Thuật toán **First Readers-Writers (Courtois 1971)** (Đọc song song, Ghi độc quyền)<br>• Phá vỡ Deadlock & chống rò rỉ permit khi Timeout<br>• **7 Bất biến toán học (Formal Invariants)**<br>• Trực quan hóa real-time qua polling 500ms & REST API | • **CTDL phẳng Zero-Pointer** trong Shared Memory<br>• Mảng ghế `Seat[32]` (**First-Fit** & phát hiện **Double-Booking**)<br>• **Binary Min-Heap $O(\log N)$** ưu tiên khách VIP (`pq_push`, `pq_pop`) |
| **File mã nguồn phụ trách chính** | • `src/server.c` (Khởi tạo SHM/Semaphores, main loop, HUD, Signal/Drain, `cleanup_resources`)<br>• `include/terminal_ui.h` (ANSI & Box-Drawing)<br>• `src/client.c` (`fork/waitpid`, `perform_transaction_unsync`, Atomic CAS) | • `include/common.h` (`safe_sem_wait`, `safe_sem_timedwait`, IPC contract)<br>• `src/client.c` (`perform_reader_transaction`, `perform_transaction_sync` phần timeout/rollback, logic kiểm định 7 Bất biến)<br>• `web_server.py`, `ui/index.html`, `ui/css/dashboard.css`, `ui/js/app.js`, `start_dashboard.*` | • `src/utils.c` (`pq_init/push/pop`, `allocate_seat_*`, `log_event`, `write_json_snapshot`)<br>• `src/server.c` (`capture_consistent_snapshot`)<br>• `src/client.c` (Tích hợp Min-Heap VIP `-v`, Giao diện Terminal Client Feed & Report Card) |

---

## 2. TRÌNH TỰ THUYẾT TRÌNH LIỀN MẠCH CỦA NHÓM (3 NGƯỜI — 6 NÚT)

### Giai đoạn 1 — Lê Cao Sơn Tiến (Mở màn: Hạ tầng IPC, Giao diện Server Terminal & Nút 1–2)
1. **Lý thuyết & Code**: Giới thiệu kiến trúc POSIX Shared Memory (`/shm_ticket_service`), vòng đời IPC ở `bin/server`, **Giao diện 1 (Server Terminal HUD)**, Counting Semaphore (`SEM_GATE`), Binary Semaphore (`SEM_MUTEX`), **Atomic CAS** (`__sync_add_and_fetch`, `__sync_bool_compare_and_swap`), Graceful Shutdown/Drain (`SIGINT/SIGTERM`) và kiểm thử Valgrind.
2. **Demo trên bảng**:
   - Bấm **Nút 2 (`2. LỖI RACE CONDITION`)**: Chứng minh khi tắt Semaphore (`sync=0`), xảy ra lỗi TOCTOU, vé bị trừ âm (`-8/5`), bán lố vé (`SUCCESS > 5`).
   - Bấm **Nút 1 (`1. ĐỒNG BỘ (SYNC ON)`)**: Chứng minh khi bật Semaphore 2 tầng, bán đúng 5/5 vé, 25 tiến trình sau nhận `OUT_OF_STOCK`, đỉnh cổng `max_active <= 3`.

---

### Giai đoạn 2 — Trần Viết Đạt (Cao trào: 2 Bài toán Kinh điển Semaphore, Giao diện Web Process Theater & Nút 3–4)
1. **Giới thiệu Giao diện 3 (Web Process Theater & Control Cockpit)**:
   - Trình bày kiến trúc giao tiếp giữa Backend (`web_server.py`) và Frontend (`ui/index.html`, `ui/js/app.js`, `ui/css/dashboard.css`):
     - Frontend polling `runtime/state.json` mỗi 500ms để dựng đồ họa thời gian thực (Process Theater, Seating Map, Permit Slots của `SEM_GATE`, trạng thái `SEM_MUTEX`, Live Audit Stream).
     - Bảng Control Cockpit gửi REST API (`POST /api/demo`, `/api/server/start`, `/api/client/run`, `/api/server/stop`) gọi trực tiếp binary C (`bin/server`, `bin/client`) trên Linux/FreeBSD và hỗ trợ mô phỏng Preview trên Windows.
2. **Trình bày Lý thuyết + Code + Demo Nút 3 (`3. READERS-WRITERS`)**:
   - Giải thích thuật toán **First Readers-Writers (Courtois et al., 1971)** tại `src/client.c` (`perform_reader_transaction`): dùng `/sem_ticket_rmutex` bảo vệ biến đếm `readers_count`. Reader đầu tiên (`readers_count == 1`) khóa `sem_mutex` chặn Writers; các Reader sau đọc **song song cùng lúc**; Reader cuối cùng (`readers_count == 0`) mở khóa cho Writers.
   - Bấm **Nút 3**: Chỉ vào 15 ô xanh dương `👁` (Readers), 10 ô xanh lá `✓` (Writers mua ghế `A1–A10`), 5 ô đỏ `×` (Hết vé), và chỉ số `total_reads = 15`, `rw_violations = 0` trong Shared Memory Panel.
3. **Trình bày Lý thuyết + Code + Demo Nút 4 (`4. CHỐNG DEADLOCK`)**:
   - Giải thích hàm `safe_sem_timedwait()` tại `include/common.h` (`CLOCK_REALTIME`, xử lý `EINTR`, bắt `ETIMEDOUT`) và kỹ thuật **Rollback Permit** (`safe_sem_post(sem_gate)`) tại `src/client.c` để không bao giờ bị rò rỉ cổng khi timeout.
   - Bấm **Nút 4**: Worker #0 giữ khóa 4 giây, 7 worker còn lại chờ quá 2 giây tự động chuyển sang màu cam `⏱ TIMEOUT`, Rollback trả cổng và thoát an toàn (`TICKETS: 4/5`, `SUCCESS: 1`, `FAILED: 0`, `TIMEOUT: 7`).
4. **Chốt hạ bằng 7 Bất biến Toán học (Formal Invariants)**:
   - Mở khung `LIVE PROCESS EXECUTION CONSOLE` chỉ 7 dòng `[ ✔ PASS ]` tự động kiểm chứng toàn bộ hệ thống.

---

### Giai đoạn 3 — Nguyễn Quốc Khánh (Khép lại: CTDL Shared Memory, Giao diện Client Terminal & Nút 5–6)
1. **Lý thuyết & Code**:
   - Giải thích **Giao diện 2 (Client Terminal TUI)**: log thời gian thực từng PID, thanh mini progress bar và bảng kết quả cuối phiên.
   - Giải thích nguyên tắc **CTDL phẳng Zero-Pointer** trong Shared Memory (`src/utils.c`):
     - Mảng ghế `Seat seats[32]`, thuật toán **First-Fit Allocation** và cơ chế phát hiện trùng ghế (`SEAT_COLLIDED`).
     - Hàng đợi ưu tiên **Binary Min-Heap $O(\log N)$** (`pq_push` sift-up, `pq_pop` sift-down) ưu tiên VIP (`priority = 1`) trước khách thường (`priority = 2`).
     - **Log Mutex (`SEM_LOG`)** + **Circular Buffer 300 sự kiện** + `capture_consistent_snapshot()` và ghi file JSON nguyên tử (`state.json.tmp` $\rightarrow$ `rename`).
2. **Demo trên bảng**:
   - Bấm **Nút 5 (`5. ƯU TIÊN KHÁCH VIP`)**: Chỉ lên **Sơ đồ ghế `A1–A8`** và Process Theater — dù 5 VIP được `fork()` cuối cùng (PID lớn nhất), Min-Heap đẩy cả 5 VIP lên lấy trọn 5 ghế đầu `A1–A5` (`★ VIP`), 3 khách thường đầu tiên lấy `A6–A8`, 12 khách thường còn lại nhận `OUT_OF_STOCK`.
   - Bấm **Nút 6 (`DỪNG / RESET`)** *(và có thể thử thanh Custom Toolbar)*: Chứng minh hệ thống dừng daemon, dọn sạch tài nguyên IPC và đưa bảng điều khiển về trạng thái `SYSTEM IDLE`.
