# BẢNG PHÂN CÔNG CÔNG VIỆC NHÓM 3 NGƯỜI & KỊCH BẢN BÁO CÁO ĐỒ ÁN
**Đề tài:** *Implement and Demo for Semaphores in IPC (SyncGate — POSIX IPC Concurrent Ticket Booking System)*

---

## 1. BẢNG CHIA VIỆC ĐỀU CHO 3 NGƯỜI (CHUẨN BÁO CÁO ĐỒ ÁN)

Bảng phân công dưới đây đảm bảo tỷ trọng công việc đồng đều (**33% – 34% – 33%**): mỗi thành viên đều trực tiếp lập trình khoảng **~420 dòng code C chuẩn POSIX**, phụ trách các cơ chế **Semaphore/IPC** riêng biệt, và có **Kịch bản Demo trực tiếp** trên bảng điều khiển để trình bày trước giảng viên.

| Tiêu chí | **Thành viên 1 ( ~33% )**<br>*(Hạ tầng IPC & Semaphore Cơ bản)* | **🔥 Thành viên 2 — BẠN ( ~34% )**<br>*(Đồng bộ Nâng cao: Readers-Writers, Anti-Deadlock & Kiểm định Bất biến)* | **Thành viên 3 ( ~33% )**<br>*(CTDL trong Shared Memory: Sơ đồ ghế, Min-Heap VIP & Giám sát)* |
| :--- | :--- | :--- | :--- |
| **Semaphore & IPC phụ trách** | • Khởi tạo POSIX Shared Memory (`shm_open`, `ftruncate`, `mmap`)<br>• Quản lý tiến trình `fork()`, `waitpid()`, bắt tín hiệu `SIGINT/SIGTERM`<br>• **Counting Semaphore (`SEM_GATE`)** & **Binary Semaphore (`SEM_MUTEX`)** cơ bản | • **Readers Mutex (`SEM_READERS_MUTEX`)** & phối hợp đa Semaphore<br>• Cơ chế **`sem_timedwait()`** chống Deadlock/Starvation, xử lý `EINTR` & **Rollback permit**<br>• Đồng bộ nguyên tử mức phần cứng CPU (**Atomic CAS**) | • **Log Mutex (`SEM_LOG`)** bảo vệ bộ đệm sự kiện<br>• Thiết kế **CTDL phẳng Zero-Pointer** trong Shared Memory<br>• Chụp ảnh bộ nhớ đồng nhất (`capture_consistent_snapshot`) |
| **Thuật toán & Logic cốt lõi** | • Quản lý vòng đời IPC (khởi tạo & dọn rác `/dev/shm`)<br>• Luồng mua vé có đồng bộ (`sync=1`) đối chiếu với lỗi **Race Condition / Over-selling** khi tắt đồng bộ (`sync=0`) | • Giải thuật **First Readers-Writers (Courtois 1971)** (Đọc song song, Ghi độc quyền)<br>• Thuật toán **Fault Injection & Timeout Recovery**<br>• Hệ thống chứng minh **7 Bất biến toán học (Formal Invariants)** | • Mảng ghế `Seat[32]`, thuật toán **First-Fit Allocation** & phát hiện **Double-Booking**<br>• Hàng đợi ưu tiên **Binary Min-Heap $O(\log N)$** cho khách VIP<br>• **Circular Buffer** 300 sự kiện & xuất JSON nguyên tử |
| **File & Vị trí Code C phụ trách** | • `src/server.c` (Khởi tạo SHM/Semaphores, main loop, `cleanup_resources`, signal handlers)<br>• `src/client.c` (Hàm `main`, `fork()`, `waitpid()`, `perform_transaction_unsync`)<br>👉 **~410 dòng C** | • `include/common.h` (`safe_sem_wait`, `safe_sem_timedwait`, định nghĩa IPC contract)<br>• `src/client.c` (`perform_reader_transaction`, `perform_transaction_sync`, Atomic CAS, Bảng `Formal Invariant Report`)<br>👉 **~430 dòng C** | • `src/utils.c` (`pq_init/push/pop`, `allocate_seat_*`, `log_event`, `write_json_snapshot`)<br>• `src/server.c` (`capture_consistent_snapshot`) + Web Cockpit (`ui/`, `web_server.py`)<br>👉 **~415 dòng C + UI** |
| **Kịch bản Demo khi lên bảng** | **Bấm Nút 1 & Nút 2**:<br>• `1. ĐỒNG BỘ (SYNC ON)`<br>• `2. LỖI RACE CONDITION` | **Bấm Nút 3 & Nút 4**:<br>• `3. READERS-WRITERS`<br>• `4. CHỐNG DEADLOCK` | **Bấm Nút 5 & Giải thích Sơ đồ ghế**:<br>• `5. ƯU TIÊN KHÁCH VIP`<br>• Giải thích Seating Map `A1..A32` & Audit Stream |

---

## 2. ĐỀ CƯƠNG THUYẾT TRÌNH & VẤN ĐÁP CHI TIẾT CHO THÀNH VIÊN 2 (BẠN)

### A. Mở đầu phần trình bày của Thành viên 2
> *"Thưa thầy, sau khi Thành viên 1 đã trình bày cơ chế Semaphore 2 tầng cơ bản (`SEM_GATE` và `SEM_MUTEX`), em xin trình bày phần **Đồng bộ hóa đa tiến trình nâng cao và Cơ chế chịu lỗi (Fault-Tolerant Synchronization)**. Trong thực tế, hệ thống đặt vé quy mô lớn sẽ đối mặt với 2 bài toán hóc búa mà Semaphore cơ bản chưa giải quyết được:*
> *1. **Nghẽn cổ chai khi truy vấn (Read Bottleneck)**: Số lượng tiến trình chỉ vào xem số vé (Readers) lớn gấp nhiều lần số tiến trình mua vé (Writers). Nếu bắt tất cả dùng chung 1 khóa `SEM_MUTEX` thì các tiến trình chỉ đọc cũng phải xếp hàng tuần tự từng người một.*
> *2. **Nguy cơ Deadlock (Treo toàn hệ thống)**: Nếu một tiến trình giữ khóa `SEM_MUTEX` trong Vùng Găng mà bị treo hoặc xử lý quá lâu, hàm `sem_wait()` truyền thống sẽ chặn vô thời hạn toàn bộ các tiến trình phía sau."*

---

### B. Trình bày Lý thuyết + Code + Demo Kịch bản 3: `3. READERS-WRITERS`

#### 1. Lý thuyết & Giải thuật (First Readers-Writers — Courtois et al., 1971)
- **Mục tiêu**: Cho phép **nhiều Readers đọc kho vé song song cùng lúc**, nhưng khi có **Writer mua vé thì phải độc quyền tuyệt đối** (không có Reader hay Writer nào khác được ở trong Vùng Găng).
- **Cơ chế Semaphore**: Bổ sung Binary Semaphore `/sem_ticket_rmutex` (khởi tạo = 1) để bảo vệ biến đếm `readers_count` trong Shared Memory:
  1. Khi một Reader vào: Khóa `sem_rmutex`, tăng `state->readers_count++`.
  2. **Nếu là Reader đầu tiên (`readers_count == 1`)**: Gọi `safe_sem_timedwait(sem_mutex, timeout_sec)` để **chặn toàn bộ Writers**.
  3. Mở khóa `sem_rmutex` để các Reader thứ 2, 3, 4... đi thẳng vào vùng đọc **song song (Parallel Reading)**!
  4. Khi Reader đọc xong: Khóa `sem_rmutex`, giảm `state->readers_count--`.
  5. **Nếu là Reader cuối cùng rời đi (`readers_count == 0`)**: Gọi `safe_sem_post(sem_mutex)` để **mở khóa cho Writers vào mua vé**.
  6. Mở khóa `sem_rmutex` và rời cổng `sem_gate`.

#### 2. Vị trí chỉ vào Code C
- File `src/client.c` — Hàm `perform_reader_transaction()` (dòng 92 – 195).
- Chốt kiểm tra vi phạm Đọc/Ghi trong `perform_transaction_sync()` (dòng 291 – 293):
  ```c
  if (state->readers_count > 0) {
      state->rw_violations++;
  }
  ```

#### 3. Thao tác Demo & Giải thích kết quả trên màn hình
- **Bấm nút**: `3. READERS-WRITERS` (hoặc chạy `make rw-demo`).
- **Thông số**: 10 vé (`A1..A10`), Cổng `Gate = 5`, 30 tiến trình (**15 Readers + 15 Writers**).
- **Giải thích số liệu**:
  - Trên **Process Theater**: 15 tiến trình Reader hiện màu xanh dương `👁 Pxxxxx` (đọc song song), 10 tiến trình Writer đầu tiên hiện màu xanh lá `✓ Pxxxxx` (mua thành công 10 ghế `A1..A10`), 5 tiến trình Writer cuối hiện màu đỏ `× Pxxxxx` (hết vé).
  - Trên **Bảng Shared Memory**:
    - `total_reads = 15`: Đủ 15 tiến trình đọc kho vé.
    - `rw_violations = 0`: Chứng minh tuyệt đối không có bất kỳ thời điểm nào Writer và Reader xung đột trong Vùng Găng.

---

### C. Trình bày Lý thuyết + Code + Demo Kịch bản 4: `4. CHỐNG DEADLOCK`

#### 1. Lý thuyết & Giải thuật (`sem_timedwait` + Permit Rollback)
- **Vấn đề của `sem_wait()`**: Chặn vô hạn (Indefinite Blocking). Nếu tiến trình giữ khóa bị treo, toàn bộ hệ thống rơi vào Deadlock/Starvation.
- **Cài đặt `safe_sem_timedwait(sem_t *sem, int timeout_sec)`** tại `include/common.h` (dòng 49 – 71):
  - Lấy thời gian thực tuyệt đối từ nhân Linux: `clock_gettime(CLOCK_REALTIME, &ts)` và cộng thêm `ts.tv_sec += timeout_sec`.
  - Gọi `sem_timedwait(sem, &ts)` trong vòng lặp `while`:
    - Nếu bị ngắt bởi tín hiệu hệ thống (`errno == EINTR`): tự động lặp lại lời gọi mà không làm trôi mốc deadline.
    - Nếu hết thời gian chờ (`errno == ETIMEDOUT`): trả về mã lỗi để tiến trình chủ động hủy giao dịch.
- **Kỹ thuật Rollback chống rò rỉ Permit (Semaphore Permit Leak Prevention)** tại `src/client.c` (dòng 272 – 281):
  - Khi một Writer đã vượt qua cổng `sem_gate` (chiếm 1 permit cổng và tăng `active_clients`), nhưng bị timeout khi chờ `sem_mutex`:
  - Tiến trình **bắt buộc phải Rollback** trước khi thoát:
    ```c
    __sync_sub_and_fetch(&state->active_clients, 1);
    safe_sem_post(sem_gate);
    __sync_fetch_and_add(&state->timeout_orders, 1);
    safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
    _exit(EXIT_FAILURE);
    ```
  - Nhờ `safe_sem_post(sem_gate)`, permit của cổng được trả lại đầy đủ, cổng không bao giờ bị nghẽn chết.

#### 2. Thao tác Demo & Giải thích kết quả trên màn hình
- **Bấm nút**: `4. CHỐNG DEADLOCK` (hoặc chạy `make timeout-demo`).
- **Thông số**: 5 vé, Cổng `Gate = 3`, 8 tiến trình, ngưỡng Timeout = 2 giây. Tiến trình đầu tiên sau khi giữ `sem_mutex` sẽ giả lập bị treo `sleep(4)` (4 giây).
- **Giải thích số liệu**:
  - `TICKETS: 4 / 5` | `SUCCESS: 1` | `FAILED (HẾT VÉ): 0` | `TIMEOUT (CHỐNG TREO): 7`.
  - Tiến trình đầu tiên giữ khóa 4 giây rồi mua ghế `A1` thành công (`SUCCESS = 1`, vé còn `4/5`).
  - 7 tiến trình phía sau chờ đúng 2 giây thấy quá hạn (`ETIMEDOUT`) nên tự động Rollback trả cổng `sem_gate` và thoát an toàn (hiển thị **7 ô màu cam `⏱ Pxxxxx`**). Tổng số tiến trình: $1 + 0 + 7 = 8$.

---

### D. Chốt hạ: Hệ thống Kiểm định 7 Bất biến Toán học (Formal Invariants)
Chỉ vào khung `LIVE PROCESS EXECUTION CONSOLE` (code tại `src/client.c` dòng 710 – 775):
1. **No Over-selling**: `successful_orders <= total_capacity`
2. **Non-negative Stock**: `tickets_left >= 0`
3. **Gate Rate-limit**: `max_active_clients <= gate_limit`
4. **Conservation of Mass**: `successful_orders + tickets_left == total_capacity`
5. **R/W Mutual Exclusion**: `rw_violations == 0`
6. **Seat Mutual Exclusion**: `double_booking_count == 0`
7. **Deadlock Prevention**: `sem_timedwait` giải phóng hoàn toàn các tiến trình quá hạn.

---

## 3. TÓM TẮT PHẦN TRÌNH BÀY CỦA THÀNH VIÊN 1 & THÀNH VIÊN 3 (ĐỂ PHỐI HỢP NHÓM)

### Phần của Thành viên 1 (Mở màn báo cáo)
- **Lý thuyết**: Giải thích cách Server tạo vùng nhớ `/shm_ticket_service` bằng `shm_open` + `ftruncate` + `mmap(MAP_SHARED)`, khởi tạo 4 Named Semaphores bằng `sem_open`, bắt tín hiệu `SIGINT/SIGTERM` để `munmap`, `shm_unlink`, `sem_unlink` sạch sẽ. Giải thích cách Client dùng `fork()` sinh 30 tiến trình con chạy song song.
- **Demo**:
  - Bấm **`2. LỖI RACE CONDITION`** trước: Cho thầy xem khi `sync=0`, số vé bị âm (`-8/5`), bán lố vé (`SUCCESS > 5`).
  - Bấm **`1. ĐỒNG BỘ (SYNC ON)`**: Cho thầy xem khi bật `SEM_GATE` (limit 3) và `SEM_MUTEX` (1), bán đúng 5 vé (`0/5`), 25 tiến trình nhận `OUT_OF_STOCK`, `max_active <= 3`.

### Phần của Thành viên 3 (Khép lại báo cáo)
- **Lý thuyết**: Giải thích tại sao trong Shared Memory không được dùng con trỏ động (`malloc`/pointer) mà phải dùng mảng phẳng tĩnh. Trình bày 3 Cấu trúc dữ liệu trong `src/utils.c`:
  1. **Mảng ghế `Seat seats[32]` & Thuật toán First-Fit** (`allocate_seat_synchronized` vs `allocate_seat_unsynchronized` phát hiện `SEAT_COLLIDED`).
  2. **Hàng đợi ưu tiên `PriorityQueue` (Binary Min-Heap $O(\log N)$)** với `pq_push` (sift-up) và `pq_pop` (sift-down) ưu tiên khách VIP (`priority = 1`) trước khách thường (`priority = 2`).
  3. **Circular Audit Buffer (`logs[300]`)** bảo vệ bởi `/sem_ticket_log` và cơ chế xuất file `state.json` nguyên tử (ghi ra `state.json.tmp` rồi `rename`).
- **Demo**:
  - Bấm **`5. ƯU TIÊN KHÁCH VIP`**: Chỉ vào Sơ đồ ghế `A1..A8` và Process Theater — dù 5 tiến trình VIP sinh ra cuối cùng (PID lớn nhất ở hàng cuối), nhờ Min-Heap trong Shared Memory, cả 5 VIP đều được phục vụ trước và lấy trọn 5 ghế đầu `A1..A5` (`★ VIP`), nhường 3 ghế cuối `A6..A8` cho 3 khách thường đến sớm nhất!
