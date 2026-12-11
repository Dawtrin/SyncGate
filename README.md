# SyncGate — POSIX IPC-Based Concurrent Ticket Booking System

> **Hệ thống Giám sát & Đặt vé Đa tiến trình trên Bộ nhớ chia sẻ (POSIX Shared Memory) và Đồng bộ hóa tiến trình (POSIX Semaphores).**  
> *Đồ án thực hành môn Lập trình Hệ thống (System Programming Coursework).*

---

## MỤC LỤC
1. [Giới thiệu & Kiến trúc Cốt lõi](#1-giới-thiệu--kiến-trúc-cốt-lõi)
2. [Hệ Thống 3 Giao Diện: "Tam Giác Giám Sát" (Process Observability Triangle)](#2-hệ-thống-3-giao-diện-tam-giác-giám-sát-process-observability-triangle)
3. [Hướng dẫn Cài đặt & Chạy Dự án (Ubuntu Linux / FreeBSD APUE / Windows Preview)](#3-hướng-dẫn-cài-đặt--chạy-dự-án-ubuntu-linux--freebsd-apue--windows-preview)
4. [Kịch bản Demo Trình diễn (Thuyết trình trước Giảng viên)](#4-kịch-bản-demo-trình-diễn-thuyết-trình-trước-giảng-viên)
5. [Cấu trúc Thư mục Dự án](#5-cấu-trúc-thư-mục-dự-án)
6. [Tham số Dòng lệnh (CLI Options)](#6-tham-số-dòng-lệnh-cli-options)
7. [Kiểm thử Rò rỉ Bộ nhớ với Valgrind](#7-kiểm-thử-rò-rỉ-bộ-nhớ-với-valgrind)

---

## 1. Giới thiệu & Kiến trúc Cốt lõi

SyncGate mô phỏng bài toán **đặt vé đồng thời (Rate-Limited Concurrent Ticket Booking)** có quy mô lớn:
- **Tài nguyên hạn chế**: Kho vé quản lý theo từng ghế cụ thể `A1–A32` (mặc định 5 vé, tối đa `MAX_SEATS = 32`).
- **Tải truy cập cao**: Nhiều tiến trình độc lập (mặc định 30) được tạo ra đồng thời bằng `fork()`.
- **Cơ chế điều phối POSIX IPC (4 Named Semaphores + 1 Shared Memory)**:
  1. **Counting Semaphore (`/sem_ticket_gate`)**: Cổng điều tiết lưu lượng (Rate-limiting gate), chỉ cho phép tối đa `K` tiến trình (mặc định 3) cùng vào vùng kiểm soát một thời điểm.
  2. **Binary Semaphore (`/sem_ticket_mutex`)**: Khóa loại trừ tương hỗ (Mutex), bảo vệ Vùng Găng (Critical Section) khi cấp phát ghế và cập nhật số lượng vé.
  3. **Binary Semaphore (`/sem_ticket_rmutex`)**: Khóa bảo vệ biến đếm `readers_count` trong bài toán **First Readers-Writers (Courtois 1971)**, cho phép nhiều Reader đọc song song cùng lúc nhưng chặn tuyệt đối xung đột với Writer.
  4. **Binary Semaphore (`/sem_ticket_log`)**: Khóa bảo vệ bộ đệm log vòng (Circular Buffer 300 sự kiện) độc lập, bảo đảm timeline audit diễn ra đúng thời gian thực (`WAIT` ➔ `GATE` ➔ `MUTEX` ➔ `EXIT`).
  5. **POSIX Shared Memory (`/shm_ticket_service`)**: Bộ nhớ dùng chung cư trú trực tiếp trong RAM, lưu trữ cấu trúc phẳng (zero-pointer) `SystemState` bao gồm mảng ghế `Seat[32]`, hàng đợi ưu tiên `PriorityQueue` (Binary Min-Heap $O(\log N)$) và bộ đệm log vòng.

```
                      ┌─────────────────────────────────────┐
                      │    GIAO DIỆN 3: WEB PROCESS THEATER │
                      │       (Góc nhìn Trực quan Hóa)      │
                      └──────────────────▲──────────────────┘
                                         │
                             Polling 500ms (state.json)
                                         │
   ┌─────────────────────────────────────┴─────────────────────────────────────┐
   │                                                                           │
┌──┴───────────────────────────────┐                   ┌───────────────────────┴───┐
│   GIAO DIỆN 1: SERVER TERMINAL   │ ──(Shared Mem)──> │   GIAO DIỆN 2: CLIENT     │
│   (Góc nhìn Vĩ mô Quản trị)      │ <──(Tranh chấp)── │   (Góc nhìn Vi mô Sự kiện)│
└──────────────────────────────────┘                   └───────────────────────────┘
```

---

## 2. Hệ Thống 3 Giao Diện: "Tam Giác Giám Sát" (Process Observability Triangle)

Hệ thống được trang bị **3 giao diện đồng bộ hoàn hảo** theo cùng một triết lý thiết kế công nghệ cao (Modern High-Tech TUI & Web Process Theater):

### 🟢 Giao diện 1: Terminal 1 — Server Daemon (`bin/server`)
*Đóng vai trò "Đài Kiểm Soát Không Lưu" (Resource Authority).*
- **Bản chất**: Là một **tiến trình nền (Daemon)** chạy dài hạn, sở hữu chu kỳ sống của IPC (`O_CREAT` / `shm_unlink`).
- **Nhiệm vụ**: Cấp phát cấu trúc bộ nhớ trong RAM, thiết lập Semaphore, và định kỳ mỗi 500ms chụp ảnh trạng thái xuất ra `runtime/state.json`.
- **Đặc điểm CLI UX**:
  - **Khung viền Box-Drawing (`╔═╗`, `║`)**: Trình bày thông số hệ thống rõ ràng.
  - **Live HUD Monitor**: Một dòng trạng thái cố định cập nhật mượt mà tại chỗ bằng `\r`, kèm thanh hiển thị kho vé động: `Stock: [████░░░░] 60%  3/5 │ Gate: 2/3 (Peak: 3) │ Sold: 2`.
  - **Final Metrics Report**: Tự động xuất bảng tổng kết chỉ số an toàn khi nhấn `Ctrl+C`.

### 🔵 Giao diện 2: Terminal 2 — Client Traffic Generator (`bin/client`)
*Đóng vai trò "Chiến Trường Tranh Chấp" (Worker Fleet).*
- **Bản chất**: Là một **Batch Job chớp nhoáng**, dùng `fork()` sinh ra 30 tiến trình con độc lập cùng lúc xông vào tranh chấp.
- **Nhiệm vụ**: Từng PID thực hiện chu trình: Xin permit cổng ➔ Giữ mutex ➔ Trừ vé/Báo hết vé ➔ Nhả mutex ➔ Rời cổng.
- **Đặc điểm CLI UX**:
  - **Transaction Feed**: Dòng log từng PID có màu trạng thái và thanh mini progress:
    `[PID 14021] [ ✔ BOOK_SUCCESS ] Stock: 4/5 [████░] Gate: 2/3`
  - **Bảng Thẩm Định Bất Biến (Formal Invariant Verification Report Card)**: Tự động kiểm tra 7 định luật bất biến toán học:
    1. `No Over-selling`: Số vé bán ra $\le$ Tổng dung lượng ban đầu.
    2. `Non-negative Stock`: Số vé còn lại $\ge 0$.
    3. `Gate Rate-limit`: Số tiến trình đồng thời $\le$ Giới hạn Counting Semaphore.
    4. `Conservation of Mass`: $\text{Vé đã bán} + \text{Vé còn lại} = \text{Tổng dung lượng ban đầu}$.
    5. `R/W Mutual Exclusion`: Số lần xung đột Đọc/Ghi (`rw_violations`) $= 0$.
    6. `Seat Mutual Exclusion`: Số ghế bị đặt trùng (`double_booking_count`) $= 0$.
    7. `Deadlock Prevention`: Cơ chế `sem_timedwait()` giải phóng an toàn các tiến trình quá thời gian chờ.

### 🟣 Giao diện 3: Web Process Theater & Control Cockpit (`http://localhost:8080/ui/`)
*Đóng vai trò "Sân Khấu Trực Quan Hóa & Bảng Điều Khiển" (Visual Cockpit).*
- **Bản chất**: Ứng dụng web Single-Page thời gian thực kết nối qua polling `runtime/state.json` (500ms) và REST API điều khiển tiến trình.
- **Nhiệm vụ**: Biến các con số microsecond trừu tượng trong RAM thành đồ họa trực quan:
  - **Interactive Control Cockpit**: 5 nút chạy nhanh 5 kịch bản + thanh cấu hình tùy chỉnh tham số (`Vé`, `Cổng`, `Clients`, `Readers`, `VIP`, `Timeout`, `Treo 4s`).
  - **Dynamic Process Theater**: Hiển thị trạng thái từng tiến trình (`WAITING`, `GATE`, `MUTEX`, `READ`, `SUCCESS`, `VIP`, `HẾT VÉ`, `TRÙNG GHẾ`, `TIMEOUT`).
  - **Explicit Seat Inventory Map (`A1–A32`)**: Sơ đồ từng ghế đổi màu trực tiếp theo chủ sở hữu PID (`FREE`, `BOOKED`, `★ VIP`, `⚡ DOUBLE-BOOKED`).
  - **Permit Slots**: Hiển thị trực tiếp các chỗ trống của Counting Semaphore bằng các chấm tròn `●` (used) / `○` (free).
  - **Cảnh báo Đỏ**: Tự động nhấp nháy đỏ `× DATA CORRUPTED / OVER-SOLD` khi phát hiện trạng thái bán lố ở chế độ không đồng bộ.

---

## 3. Hướng dẫn Cài đặt & Chạy Dự án (Ubuntu Linux / FreeBSD APUE / Windows Preview)

Hệ thống hỗ trợ chạy native chuẩn POSIX trên **Ubuntu Linux** và **FreeBSD (APUE)**, đồng thời có chế độ **Windows Preview** để xem trước toàn bộ giao diện Web Cockpit ngay trên Windows.

### A. Chạy thật trên Ubuntu Linux (Khuyên dùng)
```bash
# 1. Cài đặt công cụ biên dịch (nếu chưa có)
sudo apt update
sudo apt install build-essential gcc make python3 valgrind git -y

# 2. Tải dự án từ GitHub và biên dịch
git clone https://github.com/Dawtrin/SyncGate.git
cd SyncGate
make clean && make
```

### B. Chạy thật trên máy ảo FreeBSD (APUE)
`Makefile` sử dụng `CC ?= cc` và cờ `-D__BSD_VISIBLE=1`, tự động tương thích với `clang` trên FreeBSD:
```sh
git clone https://github.com/Dawtrin/SyncGate.git
cd SyncGate
make clean && make
```
*(Lưu ý: Trên FreeBSD, POSIX Shared Memory do nhân quản lý trực tiếp không mount tại `/dev/shm`; bạn có thể kiểm tra bằng `posixshmcontrol ls` khi Server đang chạy.)*

### C. Xem trước nhanh trên Windows (Preview / Simulation Mode)
Yêu cầu có Python 3 trên máy Windows:
- **Cách 1 (1-Click)**: Nhấp đúp file `start_dashboard.bat` để tự động khởi động server và mở trình duyệt tại `http://localhost:8080/ui/`.
- **Cách 2 (Terminal)**: Chạy `python web_server.py 8080` rồi mở `http://localhost:8080/ui/`.

*Kết quả biên dịch trên Linux/FreeBSD:* Hai file thực thi được tạo trong thư mục `bin/`:
- `bin/server`
- `bin/client`

---

## 4. Kịch bản Demo Trình diễn (Thuyết trình trước Giảng viên)

Hệ thống hỗ trợ **2 phương thức điều khiển**:
1. ⭐ **Phương thức 1: Điều khiển 1-Click trực tiếp trên Web UI** (Tiện lợi, chuyên nghiệp, không cần gõ lệnh).
2. **Phương thức 2: Điều khiển qua dòng lệnh Terminal** (Dành cho lúc giảng viên yêu cầu kiểm tra câu lệnh shell Linux).

---

### ⭐ PHƯƠNG THỨC 1: ĐIỀU KHIỂN 100% BẰNG NÚT BẤM TRÊN WEB UI (KHUYÊN DÙNG)

Bạn chỉ cần khởi động Web Cockpit một lần duy nhất:
```bash
make web
# hoặc: python3 web_server.py 8080
```
Mở trình duyệt truy cập: **`http://localhost:8080/ui/`**.

Trên đầu trang xuất hiện bảng **INTERACTIVE CONTROL COCKPIT** với **5 nút kịch bản** và nút **DỪNG / RESET**:
* **Nút `[ 1. ĐỒNG BỘ (SYNC ON) ]`**: Tự động bật server 5 vé, gate 3 và bắn 30 worker. Các slot tiến trình sáng đèn, từng ghế A1-A5 được cấp phát độc quyền.
* **Nút `[ 2. LỖI RACE CONDITION ]`**: Tắt Semaphore, bắn 30 tiến trình tranh chấp tự do. Ngay lập tức phát hiện trùng ghế `⚡ TRÙNG GHẾ (DOUBLE-BOOKED)` và vé bị bán âm!
* **Nút `[ 3. READERS-WRITERS ]`**: Chạy 15 Readers đọc song song và 15 Writers ghi vé. Chứng minh nhiều reader cùng đọc không bị nghẽn.
* **Nút `[ 4. CHỐNG DEADLOCK ]`**: Giả lập Worker 0 bị đơ 4s. Chứng minh các worker khác sau 2s tự động timeout và thoát an toàn bằng `sem_timedwait()`.
* **Nút `[ 5. ƯU TIÊN KHÁCH VIP ]`**: Mô phỏng Hàng đợi ưu tiên Min-Heap trong Shared Memory. Các tiến trình VIP (Priority 1) tự động vượt lên trước để chọn các ghế đẹp nhất (A1, A2...) trước khách thường!
* **Nút `[ DỪNG / RESET ]`**: Dọn dẹp sạch tiến trình nền, sơ đồ ghế và RAM `/dev/shm`.
* 📟 **Khung `LIVE PROCESS EXECUTION CONSOLE`**: Hiển thị toàn bộ log chi tiết và bảng thẩm định Invariant của chương trình C ngay trên web.

---

### PHƯƠNG THỨC 2: ĐIỀU KHIỂN THỦ CÔNG QUA TERMINAL LINUX

### Setup Màn hình Trình diễn (1 Trình duyệt + 2 Terminal)

Chia đôi màn hình:
- **Nửa bên trái**: Mở Trình duyệt (Firefox/Chrome) truy cập: `http://localhost:8080/ui/`
- **Nửa bên phải**: Mở 2 cửa sổ Terminal (Terminal 1 ở trên, Terminal 2 ở dưới).

---

### Kịch bản 1: Demo Có Đồng Bộ (Semaphore ON — `sync=1`)

#### 1. Khởi động Web Server (để phục vụ giao diện Web & API):
Tại một tab terminal nền, chạy:
```bash
python3 web_server.py 8080
```
Mở trình duyệt vào: `http://localhost:8080/ui/`.

#### 2. Terminal 1 — Bật Server Daemon:
```bash
./bin/server -t 5 -g 3 -s 1
```
> **Giải thích với Giảng viên:**  
> *"Server tạo ra vùng nhớ chia sẻ `sizeof(SystemState)` bytes trong RAM (`/dev/shm`), tạo Counting Semaphore giới hạn 3 tiến trình và các Binary Semaphore làm Mutex. Hệ thống chuyển sang trạng thái SYSTEM ONLINE với 5 ghế trống `A1–A5`."*

#### 3. Terminal 2 — Bắn tải 30 Client:
```bash
./bin/client -n 30
```
> **Giải thích với Giảng viên:**  
> *"Client dùng `fork()` tạo ra 30 tiến trình độc lập. Trên Terminal 2, từng PID in ra kết quả đặt vé. Đồng thời trên Web UI, các slot tiến trình sáng đèn, permit cổng đổi màu và bảng log tuôn ra theo thời gian thực. Bảng Invariant ở cuối Terminal 2 chứng nhận: Đúng 5 vé được bán ra, 25 yêu cầu bị từ chối, kho vé không âm và bảo toàn số lượng."*

#### 4. Dừng Server an toàn:
Tại Terminal 1, nhấn `Ctrl+C`. Server dọn sạch toàn bộ tài nguyên trong `/dev/shm` và in bảng tổng kết.

---

### Kịch bản 2: Demo Tranh Chấp Dữ Liệu (Race Condition — `sync=0`)

#### 1. Terminal 1 — Bật Server tắt cơ chế đồng bộ:
```bash
./bin/server -t 5 -g 3 -s 0
```

#### 2. Terminal 2 — Bắn 30 Client tranh chấp tự do:
```bash
./bin/client -n 30
```
> **Quan sát kết quả:**  
> - Terminal 2 hiện các cảnh báo đỏ rực: `[ ⚠ OVER-SOLD ] (CORRUPTED! NEGATIVE INVENTORY)`.
> - Số vé bán ra vượt quá 5 (ví dụ bán được 15-20 vé dù chỉ có 5 vé ban đầu).
> - Số vé còn lại bị âm (`tickets_left < 0`).
> - Trên Web UI: Lập tức xuất hiện dòng cảnh báo đỏ chớp nháy: **`× DATA CORRUPTED / OVER-SOLD`**.
> - Bảng Audit cuối Terminal 2 kết luận: **`RACE CONDITION DEMONSTRATED SUCCESSFULLY`**.

---

### Kịch bản 3: Demo Bài toán Readers-Writers (Kinh điển OS bằng Semaphores)

Bài toán: Hàng loạt người dùng cùng xem số lượng vé còn lại (Readers), trong khi các người dùng khác đặt mua vé (Writers).
- **Readers**: Được phép vào đọc song song cùng lúc, không chặn lẫn nhau (`max_active_readers >= 1`).
- **Writers**: Độc quyền truy cập Vùng găng qua `/sem_ticket_mutex`. Khi Writer ghi vé, không Reader nào được đọc.
- **Semaphore điều phối**: `/sem_ticket_rmutex` (bảo vệ biến đếm `readers_count`) kết hợp `/sem_ticket_mutex`.

```bash
# Chạy demo tự động: 10 vé, gate 5, 30 workers (15 Readers + 15 Writers)
./scripts/run_rw_demo.sh

# Hoặc chạy thủ công:
# Terminal 1:
./bin/server -t 10 -g 5 -s 1
# Terminal 2:
./bin/client -n 30 -r 15 -T 3
```
> **Quan sát kết quả:**  
> - Các dòng log tím `[ 👁 READ_STOCK ]` hiển thị nhiều Reader đọc song song đồng thời.
> - Bảng Invariant xác nhận: `Peak Concurrent Readers >= 1`, và `R/W Mutual Exclusion Violations: 0`.

---

### Kịch bản 4: Demo Chống Bế Tắc (Deadlock & Starvation Prevention via `sem_timedwait`)

Vấn đề thực tế: Nếu 1 tiến trình bị treo hoặc chết bất đắc kỳ tử khi đang giữ khóa, dùng `sem_wait()` thông thường sẽ khiến toàn bộ hệ thống bị **Deadlock vĩnh viễn**.
SyncGate giải quyết bằng **`sem_timedwait()`**:
- Giả lập tình huống lỗi: 1 worker bị đơ chiếm giữ lock 4 giây (`-d`).
- Các worker khác được cấu hình thời gian chờ tối đa 2 giây (`-T 2`).

```bash
# Chạy demo tự động:
./scripts/run_timeout_demo.sh

# Hoặc chạy thủ công:
# Terminal 1:
./bin/server -t 5 -g 3 -s 1
# Terminal 2:
./bin/client -n 8 -T 2 -d
```
> **Quan sát kết quả:**  
> - Worker #0 giữ lock và giả lập ngủ 4s.
> - Các worker khác sau đúng 2s phát hiện timeout, in cảnh báo `[ ⏱ TIMEOUT ]`, tự động giải phóng permit cổng và thoát an toàn.
> - Toàn bộ chương trình kết thúc êm đẹp sau 4s mà **hoàn toàn KHÔNG bị treo/Deadlock**.

---

### Kịch bản 5: Demo Hàng đợi Ưu tiên Khách VIP (Shared Memory Binary Min-Heap)

Bài toán: Hệ thống có 8 ghế (`A1–A8`), 20 tiến trình đặt vé đồng thời gồm **15 khách thường** (được `fork()` trước, PID nhỏ) và **5 khách VIP** (được `fork()` sau, PID lớn).
- **Cấu trúc dữ liệu**: Binary Min-Heap phẳng (`PriorityQueue`) đặt trực tiếp trong Shared Memory (`O(log N)`, không dùng con trỏ).
- **Kết quả**: Cả 5 khách VIP (Priority 1) đều vượt lên đầu hàng đợi lấy trọn 5 ghế đầu `A1–A5` (`★ VIP`), 3 khách thường đầu tiên lấy `A6–A8`, 12 khách thường còn lại nhận `OUT_OF_STOCK`.

```bash
# Chạy demo tự động:
./scripts/run_vip_demo.sh

# Hoặc chạy thủ công:
# Terminal 1:
./bin/server -t 8 -g 4 -s 1
# Terminal 2:
./bin/client -n 20 -v 5 -T 3
```

---

### Cách Chạy Tự Động Bằng 1 Script Duy Nhất
Dự án cung cấp bộ script tự động hóa hoàn toàn cho cả 5 kịch bản (cấp quyền thực thi nếu cần: `chmod +x scripts/*.sh start_dashboard.sh`):
```bash
./scripts/run_sync_demo.sh      # 1. Kịch bản có đồng bộ (Normal Sync)
./scripts/run_unsync_demo.sh    # 2. Kịch bản minh họa lỗi Race Condition
./scripts/run_rw_demo.sh        # 3. Kịch bản bài toán Readers-Writers
./scripts/run_timeout_demo.sh   # 4. Kịch bản chống Deadlock với sem_timedwait
./scripts/run_vip_demo.sh       # 5. Kịch bản hàng đợi ưu tiên VIP (Min-Heap)
```
Hoặc dùng Makefile:
```bash
make sync-demo
make unsync-demo
make rw-demo
make timeout-demo
make vip-demo
make web
```

---

## 5. Cấu trúc Thư mục Dự án

```
syncgate/
├── Makefile                        # Hệ thống build tự động (C99 POSIX, Linux & FreeBSD)
├── README.md                       # Tài liệu hướng dẫn toàn diện
├── web_server.py                   # Backend HTTP & REST API (Linux/FreeBSD native + Windows preview)
├── start_dashboard.bat             # Trình khởi chạy 1-click trên Windows
├── start_dashboard.sh              # Trình khởi chạy 1-click trên Linux
├── include/
│   ├── common.h                    # SystemState, Seat[32], PriorityQueue, LogEvent, safe_sem_timedwait
│   └── terminal_ui.h               # Thư viện màu ANSI, Box-Drawing, Progress Bar
├── src/
│   ├── server.c                    # Server Daemon: Quản trị IPC & Consistent Snapshot
│   ├── client.c                    # Client Generator: Fork workers, R/W, Timeout & VIP Min-Heap
│   └── utils.c                     # Min-Heap, First-Fit Seat Allocation, Circular Buffer, JSON writer
├── scripts/
│   ├── run_sync_demo.sh            # Script demo đồng bộ chuẩn
│   ├── run_unsync_demo.sh          # Script demo lỗi Race Condition & Double-Booking
│   ├── run_rw_demo.sh              # Script demo Readers-Writers Problem
│   ├── run_timeout_demo.sh         # Script demo chống Deadlock (sem_timedwait)
│   ├── run_vip_demo.sh             # Script demo ưu tiên khách VIP (Min-Heap)
│   └── run_web.sh                  # Script khởi động Web Cockpit
├── runtime/                        # (Tự tạo khi chạy) Chứa state.json snapshot thời gian thực
└── ui/
    ├── index.html                  # Giao diện Control Cockpit, Process Theater & Seating Map
    ├── css/
    │   └── dashboard.css           # Giao diện Dark Theme Industrial
    └── js/
        └── app.js                  # Engine polling 500ms và render đồ họa tiến trình/ghế
```

---

## 6. Tham số Dòng lệnh (CLI Options)

### Server Daemon (`bin/server`)
```bash
./bin/server -t <tickets> -g <gate_limit> -s <sync_mode>
```
- `-t <int>`: Tổng số vé/ghế ban đầu (Từ `1` đến `32` — `MAX_SEATS = 32`, mặc định: `5`).
- `-g <int>`: Giới hạn Counting Semaphore ở cổng (Ví dụ: `3`). Phải $> 0$.
- `-s <0|1>`: Chế độ đồng bộ: `1` = Bật Semaphore, `0` = Tắt (mô phỏng lỗi).

### Client Generator (`bin/client`)
```bash
./bin/client [options]
```
- `-n <int>`: Tổng số tiến trình worker (Mặc định: `30`, tối đa: `500`).
- `-r <int>`: Số lượng worker đóng vai trò **Reader** (chỉ đọc tồn kho). Số worker còn lại là **Writer** (đặt vé).
- `-v <int>`: Số lượng Writer đóng vai trò **VIP** (Priority 1 trong Shared Memory Min-Heap, mặc định: `0`).
- `-T <int>`: Thời gian timeout tính bằng giây cho `sem_timedwait` (Mặc định: `3`).
- `-d`: Bật cờ giả lập 1 tiến trình bị treo 4 giây để kiểm thử khả năng phòng chống Deadlock của `sem_timedwait`.

---

## 7. Kiểm thử Rò rỉ Bộ nhớ với Valgrind

Hệ thống được thiết kế chuẩn xác về quản lý tài nguyên, không rò rỉ bộ nhớ (Memory Leak) hay File Descriptor:

```bash
# Kiểm tra client với 1 worker dưới sự giám sát của Valgrind
make valgrind
```
Hoặc chạy trực tiếp:
```bash
valgrind --leak-check=full --show-leak-kinds=all ./bin/client -n 1
```

**Kỳ vọng:**
`All heap blocks were freed -- no leaks are possible` và `0 errors from 0 contexts`.

---

## 8. Giấy phép & Bản quyền
Dự án được xây dựng phục vụ mục đích học tập và nghiên cứu môn học **Lập trình Hệ thống (System Programming)**. Mọi quyền được bảo lưu.
