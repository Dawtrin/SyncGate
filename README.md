# SyncGate — POSIX IPC-Based Concurrent Ticket Booking System

> **Hệ thống Giám sát & Đặt vé Đa tiến trình trên Bộ nhớ chia sẻ (POSIX Shared Memory) và Đồng bộ hóa tiến trình (POSIX Semaphores).**  
> *Đồ án thực hành môn Lập trình Hệ thống (System Programming Coursework).*

---

## MỤC LỤC
1. [Giới thiệu & Kiến trúc Cốt lõi](#1-giới-thiệu--kiến-trúc-cốt-lõi)
2. [Hệ Thống 3 Giao Diện: "Tam Giác Giám Sát" (Process Observability Triangle)](#2-hệ-thống-3-giao-diện-tam-giác-giám-sát-process-observability-triangle)
3. [Hướng dẫn Chi tiết Chạy trên VirtualBox (Ubuntu VM)](#3-hướng-dẫn-chi-tiết-chạy-trên-virtualbox-ubuntu-vm)
4. [Kịch bản Demo Trình diễn (Thuyết trình trước Giảng viên)](#4-kịch-bản-demo-trình-diễn-thuyết-trình-trước-giảng-viên)
5. [Cấu trúc Thư mục Dự án](#5-cấu-trúc-thư-mục-dự-án)
6. [Tham số Dòng lệnh (CLI Options)](#6-tham-số-dòng-lệnh-cli-options)
7. [Kiểm thử Rò rỉ Bộ nhớ với Valgrind](#7-kiểm-thử-rò-rỉ-bộ-nhớ-với-valgrind)

---

## 1. Giới thiệu & Kiến trúc Cốt lõi

SyncGate mô phỏng bài toán **đặt vé đồng thời (Rate-Limited Concurrent Ticket Booking)** có quy mô lớn:
- **Tài nguyên hạn chế**: Số lượng vé có hạn (mặc định 5 vé).
- **Tải truy cập cao**: 30 tiến trình độc lập được tạo ra đồng thời bằng `fork()`.
- **Cơ chế điều phối POSIX IPC**:
  1. **Counting Semaphore (`/sem_ticket_gate`)**: Cổng điều tiết lưu lượng (Rate-limiting gate), chỉ cho phép tối đa 3 tiến trình cùng vào vùng kiểm soát một thời điểm.
  2. **Binary Semaphore (`/sem_ticket_mutex`)**: Khóa loại trừ tương hỗ (Mutex), bảo vệ Vùng Găng (Critical Section) khi đọc/ghi số lượng vé.
  3. **Binary Semaphore (`/sem_ticket_log`)**: Khóa bảo vệ bộ đệm log vòng (Circular Buffer) độc lập, bảo đảm timeline audit diễn ra đúng thời gian thực (Real-time Timeline: `WAIT` ➔ `GATE` ➔ `MUTEX` ➔ `EXIT`).
  4. **POSIX Shared Memory (`/shm_ticket_service`)**: Bộ nhớ dùng chung cư trú trực tiếp trong RAM (`/dev/shm`), lưu trữ trạng thái toàn cục `SystemState` và bộ đệm log vòng (Circular Buffer).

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
  - **Bảng Thẩm Định Bất Biến (Formal Invariant Verification Report Card)**: Tự động kiểm tra 4 định luật bất biến toán học:
    1. `No Over-selling`: Số vé bán ra $\le$ Tổng dung lượng ban đầu.
    2. `Non-negative Stock`: Số vé còn lại $\ge 0$.
    3. `Gate Rate-limit`: Số tiến trình đồng thời $\le$ Giới hạn Counting Semaphore.
    4. `Conservation of Mass`: $\text{Vé đã bán} + \text{Vé còn lại} = \text{Tổng dung lượng ban đầu}$.

### 🟣 Giao diện 3: Web Process Theater (`http://localhost:8080/ui/`)
*Đóng vai trò "Sân Khấu Trực Quan Hóa" (Visual Cockpit).*
- **Bản chất**: Ứng dụng web Single-Page thời gian thực kết nối qua polling `runtime/state.json`.
- **Nhiệm vụ**: Biến các con số microsecond trừu tượng trong RAM thành đồ họa trực quan:
  - **30 Process Slots**: Hiển thị trạng thái của từng tiến trình (Chờ ở Gate, Trong Vùng Găng, Thành công, Thất bại).
  - **Permit Slots**: Hiển thị trực tiếp các chỗ trống của Counting Semaphore bằng các chấm tròn `●` (used) / `○` (free).
  - **Cảnh báo Đỏ**: Tự động nhấp nháy đỏ `× DATA CORRUPTED / OVER-SOLD` khi phát hiện trạng thái bán lố ở chế độ không đồng bộ.

---

## 3. Hướng dẫn Chi tiết Chạy trên VirtualBox (Ubuntu VM)

Vì hệ thống sử dụng các System Call POSIX thuần của nhân Linux (`shm_open`, `sem_open`, `fork`, `sigaction`), môi trường khuyến nghị tốt nhất là **Ubuntu Linux trên Oracle VM VirtualBox**.

### Bước 1: Chuẩn bị Máy Ảo Ubuntu trên VirtualBox
1. Cài đặt **VirtualBox 7.x** và tải file ISO **Ubuntu 22.04 LTS** (hoặc 20.04/24.04).
2. Khởi tạo máy ảo Ubuntu (RAM tối thiểu 2GB, 2 CPU, ổ đĩa 20GB).
3. Đăng nhập vào môi trường Desktop của Ubuntu.

### Bước 2: Cài đặt Gói Công cụ Biên dịch trên Ubuntu
Mở Terminal trong Ubuntu (`Ctrl + Alt + T`), chạy lệnh:
```bash
sudo apt update
sudo apt install build-essential gcc make python3 valgrind git -y
```

### Bước 3: Đưa Thư mục Dự án `syncgate` vào Máy Ảo
Bạn có thể chọn 1 trong 2 cách:

#### Cách A: Sử dụng Shared Folder của VirtualBox (Khuyên dùng)
1. Trên menu cửa sổ VirtualBox, chọn **Devices** ➔ **Shared Folders** ➔ **Shared Folders Settings...**
2. Nhấn biểu tượng dấu `+`, chọn đường dẫn tới thư mục `F:\LTHT\syncgate` trên Windows.
3. Đặt tên Folder là `syncgate`, tích chọn **Auto-mount** và **Make Permanent**. Nhấn OK.
4. Trong Terminal của Ubuntu, cấp quyền đọc Shared Folder:
   ```bash
   sudo usermod -aG vboxsf $USER
   ```
5. **LƯU Ý QUAN TRỌNG:** Vì Shared Folder của VirtualBox dùng filesystem Windows (`vboxsf`) không hỗ trợ đầy đủ quyền thực thi POSIX Linux, **bạn nên copy thư mục dự án vào thư mục Home của Ubuntu**:
   ```bash
   # Copy sang thư mục cá nhân trên Ubuntu
   cp -r /media/sf_syncgate ~/syncgate
   cd ~/syncgate
   ```

#### Cách B: Kéo thả (Drag and Drop) hoặc Nén ZIP
- Nén thư mục `syncgate` thành file `.zip` trên Windows.
- Kéo thả vào Desktop của Ubuntu (yêu cầu bật *Devices ➔ Drag and Drop ➔ Bidirectional*).
- Giải nén: `unzip syncgate.zip -d ~/` và di chuyển vào: `cd ~/syncgate`.

---

### Bước 4: Biên dịch Dự án
Tại thư mục `~/syncgate`, gõ:
```bash
make clean
make
```
*Kết quả:* Hai file thực thi sẽ được tạo trong thư mục `bin/`:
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

Trên đầu trang xuất hiện bảng **INTERACTIVE CONTROL COCKPIT** với 4 nút bấm tương ứng 4 kịch bản:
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

#### 1. Khởi động Web Server (để phục vụ giao diện Web):
Tại một tab terminal nền, chạy:
```bash
python3 -m http.server 8080
```
Mở trình duyệt vào: `http://localhost:8080/ui/`.

#### 2. Terminal 1 — Bật Server Daemon:
```bash
./bin/server -t 5 -g 3 -s 1
```
> **Giải thích với Giảng viên:**  
> *"Server tạo ra vùng nhớ chia sẻ 16,480 bytes trong RAM (`/dev/shm`), tạo Counting Semaphore giới hạn 3 luồng và Binary Semaphore làm Mutex. Hệ thống chuyển sang trạng thái SYSTEM ONLINE với 5 vé."*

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

### Cách Chạy Tự Động Bằng 1 Script Duy Nhất
Dự án cung cấp bộ script tự động hóa hoàn toàn cho cả 4 kịch bản:
```bash
./scripts/run_sync_demo.sh      # 1. Kịch bản có đồng bộ (Normal Sync)
./scripts/run_unsync_demo.sh    # 2. Kịch bản minh họa lỗi Race Condition
./scripts/run_rw_demo.sh        # 3. Kịch bản bài toán Readers-Writers
./scripts/run_timeout_demo.sh   # 4. Kịch bản chống Deadlock với sem_timedwait
```
Hoặc dùng Makefile:
```bash
make sync-demo
make unsync-demo
make rw-demo
make timeout-demo
```

---

## 5. Cấu trúc Thư mục Dự án

```
syncgate/
├── Makefile                        # Hệ thống build tự động (CFLAGS C99 POSIX)
├── README.md                       # Tài liệu hướng dẫn toàn diện
├── include/
│   ├── common.h                    # Cấu trúc SystemState, LogEvent, safe_sem_timedwait
│   └── terminal_ui.h               # Thư viện màu ANSI, Box-Drawing, Progress Bar
├── src/
│   ├── server.c                    # Server Daemon: Quản trị tài nguyên & Snapshot
│   ├── client.c                    # Client Generator: Fork workers, R/W & Deadlock test
│   └── utils.c                     # Hàm tiện ích: Timestamp, Circular buffer, JSON writer
├── scripts/
│   ├── run_sync_demo.sh            # Script demo đồng bộ chuẩn
│   ├── run_unsync_demo.sh          # Script demo lỗi Race Condition
│   ├── run_rw_demo.sh              # Script demo Readers-Writers Problem
│   └── run_timeout_demo.sh         # Script demo chống Deadlock (sem_timedwait)
├── runtime/
│   └── state.json                  # Snapshot trạng thái thời gian thực
└── ui/
    ├── index.html                  # Giao diện Process Theater
    ├── css/
    │   └── dashboard.css           # Giao diện Dark Theme Cyberpunk
    └── js/
        └── app.js                  # Engine polling và render đồ họa tiến trình
```

---

## 6. Tham số Dòng lệnh (CLI Options)

### Server Daemon (`bin/server`)
```bash
./bin/server -t <tickets> -g <gate_limit> -s <sync_mode>
```
- `-t <int>`: Tổng số vé ban đầu (Ví dụ: `5` hoặc `10`). Phải $> 0$.
- `-g <int>`: Giới hạn Counting Semaphore ở cổng (Ví dụ: `3`). Phải $> 0$.
- `-s <0|1>`: Chế độ đồng bộ: `1` = Bật Semaphore, `0` = Tắt (mô phỏng lỗi).

### Client Generator (`bin/client`)
```bash
./bin/client [options]
```
- `-n <int>`: Tổng số tiến trình worker (Mặc định: `30`, tối đa: `500`).
- `-r <int>`: Số lượng worker đóng vai trò **Reader** (chỉ đọc tồn kho). Số worker còn lại là **Writer** (đặt vé).
- `-T <int>`: Thời gian timeout tính bằng giây cho `sem_timedwait` (Mặc định: `3`).
- `-d`: Bật cờ giả lập 1 tiến trình bị treo để kiểm thử khả năng phòng chống Deadlock của `sem_timedwait`.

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
