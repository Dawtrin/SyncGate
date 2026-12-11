# COURSEWORK_PROJECT_SPEC.md

# TÀI LIỆU ĐẶC TẢ VÀ HƯỚNG DẪN TRIỂN KHAI ĐỒ ÁN HỆ ĐIỀU HÀNH

**Học phần:** Hệ điều hành / Lập trình hệ thống  
**Tên đề tài:** Thiết kế và Hiện thực Hệ thống Phân phối Tài nguyên Đồng thời sử dụng POSIX Semaphore và Shared Memory trong Giao tiếp Liên tiến trình (IPC)  
**Kịch bản thực tiễn:** Hệ thống Giám sát & Đặt vé SyncGate Đa tiến trình (Rate-Limited Concurrent Ticket Booking System)  
**Ngôn ngữ thực thi lõi:** C (Standard C99, POSIX.1b Real-time Extensions)  
**Môi trường yêu cầu:** Linux OS (Ubuntu 20.04/22.04 LTS trên VirtualBox hoặc WSL 2)  
**Tiêu chuẩn chất lượng:** Kháng rò rỉ bộ nhớ/tài nguyên kernel (valgrind, signal handling), xử lý race condition, kiến trúc đa tiến trình độc lập.

---

## 1. YÊU CẦU ĐẶC TẢ KỸ THUẬT (SYSTEM SPECIFICATIONS)

Một đồ án đạt chuẩn đánh giá Giữa kì / Cuối kì không sử dụng mô hình "một file code gộp", mà phải giải quyết trọn vẹn 5 trụ cột kỹ thuật sau:

### 1.1. Phân tách Tiến trình Độc lập (Multi-binary Architecture)

Không dùng chung `fork()` trong một hàm `main()` duy nhất.

Phải tách thành ít nhất 2 tiến trình nhị phân độc lập:

- **`server` (Tiến trình Master/Daemon):**
  - Quản lý vòng đời Shared Memory.
  - Khởi tạo Semaphore.
  - Nhận cấu hình hệ thống qua tham số dòng lệnh (`getopt`).
  - Dọn dẹp tài nguyên khi có tín hiệu ngắt.

- **`client` (Tiến trình Worker/Load Generator):**
  - Mở tài nguyên đã cấp phát sẵn.
  - Sinh tải đồng thời (concurrency stress testing).
  - Thực hiện yêu cầu giao dịch.
  - Ghi nhận kết quả.

### 1.2. Cơ chế IPC Tiêu chuẩn POSIX

**Shared Memory có định danh:**

Sử dụng:

- `shm_open()`
- `ftruncate()`
- `mmap()`

liên kết trực tiếp vào không gian địa chỉ `/dev/shm`.

**Bộ điều phối Semaphore kép:**

- **Counting Semaphore (`sem_rate_limit`):** Điều tiết lưu lượng tải (Rate Limiting), chỉ cho phép `N` tiến trình cùng truy cập vào tầng dịch vụ cùng lúc.
- **Binary Semaphore (`sem_mutex`):** Khóa loại trừ tương hỗ, đảm bảo tính nguyên tử (Atomicity) cho việc đọc - sửa - ghi dữ liệu tồn kho.

### 1.3. Xử lý Ngắt Hệ thống & Thu hồi Tài nguyên (Fault Tolerance & Clean-up)

Phải đăng ký bộ xử lý tín hiệu (`sigaction` / `signal`) bắt các ngắt:

- `SIGINT` (Ctrl+C)
- `SIGTERM`

Đảm bảo giải phóng toàn bộ tài nguyên bằng:

- `sem_unlink()`
- `shm_unlink()`

ngay cả khi tiến trình bị hủy đột ngột, chống rò rỉ bộ nhớ kernel trên `/dev/shm`.

### 1.4. Thiết kế Vùng nhớ Chia sẻ & Circular Log Buffer

Bộ nhớ chia sẻ không chỉ chứa biến đếm đơn thuần, mà cần chứa một cấu trúc dữ liệu hoàn chỉnh:

- Số lượng vé ban đầu.
- Vé hiện tại.
- Số giao dịch thành công.
- Số giao dịch thất bại.
- **Vòng đệm log (Circular Buffer):** Lưu lại `M` sự kiện gần nhất (`Timestamp`, `Process ID`, `Event Type`, `Result`) để phục vụ cho việc kiểm toán dữ liệu và truyền lên giao diện hiển thị (UI).

---

# 2. CẤU TRÚC THƯ MỤC PROJECT

```text
syncgate/
├── Makefile                    # Script tự động build, test, clean toàn bộ dự án
├── include/
│   └── common.h                # Khai báo cấu trúc dữ liệu Shared Memory, hằng số, cờ hệ thống
├── src/
│   ├── server.c                # Tiến trình Master: Khởi tạo, cấp phát SHM, dọn dẹp tài nguyên
│   ├── client.c                # Tiến trình Worker: Mô phỏng hành vi mua vé, chịu tải đồng thời
│   └── utils.c                 # Các hàm phụ trợ: Ghi log, định dạng thời gian, xuất snapshot JSON
├── ui/
│   ├── index.html              # Giao diện Dashboard giám sát thời gian thực
│   ├── css/
│   │   └── dashboard.css       # Định dạng trực quan, màu sắc trạng thái tiến trình
│   └── js/
│       └── app.js              # Polling trạng thái, cập nhật DOM và hiệu ứng visual
├── scripts/
│   ├── run_sync_demo.sh        # Kịch bản kiểm thử chế độ có Semaphore
│   └── run_unsync_demo.sh      # Kịch bản kiểm thử chế độ không có Semaphore (Race Condition)
└── README.md                   # Hướng dẫn chi tiết cách build, chạy và nghiệm thu
```

---

# 3. THIẾT KẾ CÁC MODULE VÀ GIAO DIỆN HÀM

## 3.1. Module `include/common.h`

File chứa toàn bộ giao ước dữ liệu dùng chung giữa các tiến trình độc lập.

### Tên định danh tài nguyên

- `SHM_BACKING_NAME`: Định danh vùng nhớ, ví dụ: `"/shm_ticket_service"`.
- `SEM_MUTEX_NAME`: Định danh Binary Semaphore, ví dụ: `"/sem_ticket_mutex"`.
- `SEM_GATE_NAME`: Định danh Counting Semaphore, ví dụ: `"/sem_ticket_gate"`.

### Cấu trúc Sự kiện (`LogEvent`)

Các trường dữ liệu:

- `timestamp`: Thời gian ghi nhận theo chuẩn microsecond.
- `pid`: Mã định danh tiến trình thực thi thao tác.
- `action`: Chuỗi hành vi:
  - `"ENTER_GATE"`
  - `"ACQUIRE_LOCK"`
  - `"BOOK_SUCCESS"`
  - `"OUT_OF_STOCK"`
- `remaining_tickets`: Số lượng tồn kho sau thao tác.

### Cấu trúc Dữ liệu Hệ thống (`SystemState`)

Các trường dữ liệu:

- `is_active`: Cờ trạng thái hoạt động của hệ thống.
- `sync_enabled`: Cờ cho phép bật/tắt cơ chế Semaphore (phục vụ đối chứng thực nghiệm).
- `total_capacity`: Tổng số vé phát hành.
- `tickets_left`: Số vé còn lại trong kho.
- `successful_orders`: Số đơn đặt thành công.
- `failed_orders`: Số đơn bị từ chối do hết vé.
- `log_head`: Vị trí con trỏ ghi của Circular Buffer.
- `logs[LOG_BUFFER_SIZE]`: Mảng lưu trữ vòng đệm nhật ký giao dịch.

---

## 3.2. Module `src/server.c`

Tiến trình đóng vai trò **Quản trị viên (Admin Engine)**.

### Khởi động & Phân tích tham số

Hỗ trợ cờ dòng lệnh:

- `-t <tickets>`: Số vé ban đầu.
- `-g <gate_limit>`: Giới hạn cổng đồng thời.
- `-s <1/0>`: Bật/Tắt Semaphore.

### Cấp phát tài nguyên

Sử dụng:

```c
shm_open(..., O_CREAT | O_EXCL | O_RDWR, 0666);
```

Cấp kích thước chuẩn bằng:

```c
ftruncate(..., sizeof(SystemState));
```

Khởi tạo `sem_open()` với các mức giá trị cấu hình tương ứng.

### Giám sát & Xuất bản trạng thái

- Vòng lặp định kỳ đọc Shared Memory.
- Xuất bản trạng thái ra file JSON cho Web UI.
- Tần số cập nhật được xác định trong chương trình.

### Bắt tín hiệu & Dọn dẹp (Cleanup Handler)

Đăng ký xử lý:

- `SIGINT` (Ctrl+C)
- `SIGTERM`

Thực thi an toàn:

- `munmap()`
- `shm_unlink()`
- `sem_close()`
- `sem_unlink()`

trước khi dừng hoàn toàn.

---

## 3.3. Module `src/client.c`

Tiến trình đóng vai trò **Tải người dùng (Client Traffic Generator)**.

### Kết nối tài nguyên

Sử dụng:

```c
shm_open()
```

ở chế độ mở tài nguyên có sẵn (`O_RDWR`, không có cờ `O_CREAT`).

Ánh xạ vùng nhớ qua:

```c
mmap()
```

Mở các Semaphore có sẵn qua:

```c
sem_open()
```

### Tạo tải đồng thời

Nhận tham số dòng lệnh:

- `-n <num_clients>`: Số lượng request muốn giả lập.

Phân nhánh thành `N` tiến trình con độc lập bằng:

```c
fork()
```

### Thực thi quy trình giao dịch

Quy trình chuẩn:

1. Xin cấp quyền vào cổng:

```c
sem_wait(sem_gate);
```

2. Xin khóa miền găng:

```c
sem_wait(sem_mutex);
```

3. Kiểm tra điều kiện và trừ tồn kho:

```text
tickets_left--;
```

4. Cập nhật bản ghi vào Circular Buffer.

5. Mở khóa miền găng:

```c
sem_post(sem_mutex);
```

6. Thoát khỏi cổng kết nối:

```c
sem_post(sem_gate);
```

---

# 4. MA TRẬN KIỂM THỬ ĐỐI CHỨNG (DEMO & TESTING MATRIX)

Báo cáo kết quả đồ án phải cung cấp bảng kiểm thử đối chứng thực nghiệm với cùng một bộ dữ liệu đầu vào.

### Tham số đầu vào thử nghiệm

- **Số vé ban đầu:** `5`
- **Số lượng tiến trình Client đồng thời:** `30`
- **Sức chứa cổng đồng thời:** `3`

| Chỉ số đánh giá | Kịch bản 1: Không Đồng Bộ (`sync = 0`) | Kịch bản 2: Có Đồng Bộ (`sync = 1`) | Đánh giá kỹ thuật |
|---|---|---|---|
| Số vé bán thành công | 12 - 18 vé (Bán vượt mức) | Đúng chính xác 5 vé | Kịch bản 1 dính lỗi Over-selling do tranh chấp dữ liệu |
| Tồn kho cuối cùng | Bị âm (ví dụ: -7) | Dừng chính xác tại 0 | Kịch bản 2 đảm bảo tính toàn vẹn (Data Consistency) |
| Số request tại cổng | 30 tiến trình ùa vào cùng lúc | Tối đa 3 tiến trình cùng lúc | Counting Semaphore kiểm soát lưu lượng chuẩn xác |
| Tính toàn vẹn của Log | Các bản ghi bị đè lẫn lộn | Ghi nhận tuần tự theo microsecond | Binary Semaphore bảo vệ miền găng ghi log an toàn |

> **Lưu ý khi nghiệm thu:** Kết quả của kịch bản không đồng bộ phụ thuộc vào timing, scheduling và mức độ tranh chấp thực tế. Các con số như 12–18 hoặc -7 nên được xem là kết quả minh họa/đối chứng mục tiêu, không phải giá trị bắt buộc xuất hiện trong mọi lần chạy.

---

# 5. THIẾT KẾ GIAO DIỆN TRỰC QUAN (WEB DASHBOARD SPEC)

Giao diện Web đóng vai trò **bảng theo dõi từ xa (Remote Monitoring Console)**.

## Khu vực Đồng hồ Đo (Gauges / Cards)

### 1. Tỷ lệ tiêu thụ kho vé

- Progress bar dạng phần trăm.
- Thể hiện số vé đã bán so với tổng số vé.

### 2. Đồng hồ đếm số tiến trình trong cổng

- Hiển thị giá trị từ `0 → 3` theo cấu hình thử nghiệm.
- Giá trị phản ánh số tiến trình đang được Counting Semaphore cho phép đi qua cổng.

---

## Bảng điều phối Trạng thái Tiến trình (Thread/Process Pool Visualizer)

Danh sách các ô vuông đại diện cho từng tiến trình Client.

| Màu trạng thái | Ý nghĩa |
|---|---|
| Xám | Đang chờ bên ngoài |
| Vàng hổ phách | Đang ở bên trong cổng kết nối (Gate Passed) |
| Tím dạ quang | Đang giữ khóa và thực hiện trừ tồn kho (Critical Section) |
| Xanh lá | Hoàn tất đơn hàng thành công |
| Đỏ | Hết vé, giao dịch thất bại |

---

## Bảng Audit Log thời gian thực

- Cuộn tự động hiển thị từng dòng log.
- Log được đọc từ Circular Buffer của Shared Memory.
- Giúp hội đồng chấm thi quan sát rõ thứ tự các tiến trình được phục vụ.
- Hiển thị các thông tin quan trọng như:
  - Timestamp.
  - PID.
  - Action/Event.
  - Số vé còn lại.
  - Kết quả giao dịch.

---

# 6. LẬP TRÌNH VIÊN CẦN CHUẨN BỊ GÌ ĐỂ BẢO VỆ TRƯỚC HỘI ĐỒNG?

## 6.1. Hiểu sâu lệnh hệ thống

Phải giải thích được cơ chế hoạt động của:

### `shm_open()`

- Tạo/mở một đối tượng POSIX Shared Memory.
- Trên Linux, đối tượng này thường được thể hiện trong `/dev/shm`.
- Cho phép các tiến trình độc lập cùng truy cập một vùng nhớ vật lý logic được kernel quản lý.

### `ftruncate()`

- Dùng để thiết lập kích thước của đối tượng Shared Memory.
- Kích thước phải đủ để chứa toàn bộ `SystemState`.

Ví dụ:

```c
ftruncate(shm_fd, sizeof(SystemState));
```

### `mmap()`

- Ánh xạ vùng Shared Memory vào không gian địa chỉ của tiến trình.
- Sau khi `mmap()`, chương trình có thể thao tác với vùng dữ liệu bằng con trỏ như với bộ nhớ thông thường.
- Nhiều tiến trình có thể ánh xạ cùng một Shared Memory object và quan sát/thay đổi dữ liệu dùng chung.

---

## 6.2. Giải thích Race Condition ở mức Hợp ngữ (Assembly)

Cần nêu được bản chất của thao tác:

```c
tickets_left--;
```

không nhất thiết là một thao tác nguyên tử ở mức CPU.

Về mặt khái niệm, có thể hình dung thành chuỗi:

```text
MOV  register, [tickets_left]
ADD/SUB register, ...
MOV  [tickets_left], register
```

Ví dụ khi `tickets_left = 1`:

```text
Process A: MOV R1, [tickets_left]  → R1 = 1
Process B: MOV R2, [tickets_left]  → R2 = 1

Process A: SUB R1, 1               → R1 = 0
Process B: SUB R2, 1               → R2 = 0

Process A: MOV [tickets_left], R1 → tickets_left = 0
Process B: MOV [tickets_left], R2 → tickets_left = 0
```

Cả hai tiến trình có thể cùng quyết định rằng vẫn còn vé trước khi ghi kết quả, dẫn tới **Over-selling** và sai lệch dữ liệu.

> Lưu ý: đây là mô hình hóa để giải thích Race Condition. Assembly thực tế có thể khác tùy compiler, kiến trúc CPU và mức tối ưu hóa.

---

## 6.3. Chứng minh không rò rỉ tài nguyên

Sau khi tắt chương trình bằng:

```text
Ctrl+C
```

mở terminal và kiểm tra:

```bash
ls /dev/shm
```

Mục tiêu là chứng minh các đối tượng Shared Memory được tạo bởi chương trình đã được dọn sạch.

Có thể kiểm tra thêm các semaphore POSIX có tên trên hệ thống, tùy cách hệ thống Linux biểu diễn chúng.

Các hàm cleanup quan trọng cần chứng minh:

```c
munmap()
sem_close()
sem_unlink()
shm_unlink()
close()
```

---

# 7. CHECKLIST NGHIỆM THU ĐỒ ÁN

## Kiến trúc

- [ ] Có binary `server`.
- [ ] Có binary `client`.
- [ ] Không gộp toàn bộ chương trình vào một file `main()` duy nhất.
- [ ] `server` và `client` hoạt động độc lập.

## Shared Memory

- [ ] Sử dụng `shm_open()`.
- [ ] Sử dụng `ftruncate()`.
- [ ] Sử dụng `mmap()`.
- [ ] Shared Memory có tên định danh rõ ràng.
- [ ] Có `shm_unlink()` khi cleanup.

## Semaphore

- [ ] Có Counting Semaphore giới hạn cổng.
- [ ] Có Binary Semaphore bảo vệ Critical Section.
- [ ] Có `sem_wait()`.
- [ ] Có `sem_post()`.
- [ ] Có `sem_close()`.
- [ ] Có `sem_unlink()`.

## Signal Handling

- [ ] Bắt `SIGINT`.
- [ ] Bắt `SIGTERM`.
- [ ] Có cơ chế cleanup tập trung.
- [ ] Không để lại tài nguyên IPC sau khi chương trình kết thúc bình thường.

## Shared State

- [ ] `total_capacity`.
- [ ] `tickets_left`.
- [ ] `successful_orders`.
- [ ] `failed_orders`.
- [ ] `is_active`.
- [ ] `sync_enabled`.
- [ ] Circular Buffer.
- [ ] Timestamp microsecond.
- [ ] PID.
- [ ] Action/Event.
- [ ] Remaining tickets.

## Concurrency Test

- [ ] Test `sync = 0`.
- [ ] Test `sync = 1`.
- [ ] Cùng sử dụng bộ dữ liệu đầu vào.
- [ ] Có ít nhất 30 client process trong bài test mẫu.
- [ ] Gate limit bằng 3 trong bài test mẫu.
- [ ] Ticket capacity bằng 5 trong bài test mẫu.
- [ ] Ghi nhận và so sánh kết quả hai kịch bản.

## Dashboard

- [ ] Có progress bar kho vé.
- [ ] Có chỉ báo số process trong gate.
- [ ] Có process visualizer.
- [ ] Có trạng thái màu.
- [ ] Có Audit Log.
- [ ] Có cập nhật trạng thái theo thời gian thực hoặc polling định kỳ.

## Kiểm thử & chất lượng

- [ ] Có `Makefile`.
- [ ] Có script chạy demo đồng bộ.
- [ ] Có script chạy demo không đồng bộ.
- [ ] Có `README.md`.
- [ ] Có kiểm thử bằng Valgrind khi phù hợp.
- [ ] Không có memory leak nghiêm trọng.
- [ ] Không có IPC resource leak sau cleanup.
- [ ] Có tài liệu giải thích Race Condition.
- [ ] Có minh họa cơ chế Semaphore và Shared Memory.

---

# 8. MỤC TIÊU CUỐI CÙNG CỦA ĐỒ ÁN

Đồ án phải chứng minh được ba vấn đề cốt lõi:

1. **Shared Memory** cho phép các tiến trình độc lập trao đổi và cập nhật trạng thái dùng chung.
2. **Semaphore** giải quyết vấn đề đồng thời:
   - Counting Semaphore kiểm soát số lượng tiến trình đi vào hệ thống.
   - Binary Semaphore bảo vệ vùng dữ liệu quan trọng.
3. Khi loại bỏ cơ chế đồng bộ, **Race Condition** có thể làm dữ liệu tồn kho mất nhất quán và dẫn đến Over-selling.

Mục tiêu cuối cùng không chỉ là xây dựng một chương trình đặt vé, mà là **chứng minh bằng thực nghiệm cách hệ điều hành hỗ trợ IPC, synchronization, process scheduling và resource management trong một hệ thống đồng thời thực tế**.


---

# 9. ĐỊNH HƯỚNG CHUẨN THEO YÊU CẦU GỐC CỦA HỌC PHẦN

## 9.1. Yêu cầu gốc

> **Implement and Demo for Semaphores in IPC**

Đồ án phải ưu tiên chứng minh rõ việc **hiện thực và trình diễn Semaphore trong giao tiếp/liên kết giữa các tiến trình (IPC)**.

Hệ thống SyncGate đóng vai trò **bài toán thực tế để minh họa Semaphore**, không được làm lu mờ mục tiêu cốt lõi của học phần.

### Mục tiêu học tập cốt lõi

Đồ án phải chứng minh được:

1. Hiện thực POSIX Named Semaphore.
2. Hiện thực Binary Semaphore cho Mutual Exclusion.
3. Hiện thực Counting Semaphore cho Concurrency Control / Rate Limiting.
4. Sử dụng Semaphore để đồng bộ các tiến trình độc lập.
5. Sử dụng Shared Memory làm kênh dữ liệu IPC.
6. Tạo và tái hiện Race Condition khi không có đồng bộ.
7. Chứng minh tính đúng đắn khi bật Semaphore.
8. So sánh thực nghiệm Semaphore `ON` và `OFF`.
9. Xử lý tín hiệu và thu hồi tài nguyên IPC an toàn.

---

## 9.2. Semaphore là trọng tâm của kiến trúc

Kiến trúc tổng thể phải thể hiện rõ mối quan hệ:

```text
                         ┌─────────────────────┐
                         │       SERVER        │
                         │      server.c       │
                         └──────────┬──────────┘
                                    │
                   ┌────────────────┼────────────────┐
                   │                │                │
                   ▼                ▼                ▼
             Shared Memory     Counting SEM      Binary SEM
             /dev/shm/...      gate_limit=3      mutex=1
                   │                │                │
                   └────────────────┼────────────────┘
                                    │
                         ┌──────────▼──────────┐
                         │       CLIENT        │
                         │      client.c       │
                         └──────────┬──────────┘
                                    │
                         fork() × 30 processes
                                    │
             ┌──────────────────────┼──────────────────────┐
             ▼                      ▼                      ▼
          Client 1               Client 2              Client 30
             │                      │                      │
             └──────────────┬───────┴──────────────────────┘
                            ▼
                     COUNTING SEM
                       max = 3
                            │
                            ▼
                       BINARY SEM
                         mutex
                            │
                            ▼
                    Critical Section
                            │
                    ┌───────┴────────┐
                    ▼                ▼
                 SUCCESS          FAILED
                    │                │
                    └───────┬────────┘
                            ▼
                     Shared Memory
                     Circular Log
                            │
                            ▼
                       Web Dashboard
```

**Nguyên tắc thiết kế:**

- Shared Memory = nơi các process chia sẻ trạng thái.
- Counting Semaphore = giới hạn số process được phép vào tầng dịch vụ.
- Binary Semaphore = bảo vệ Critical Section.
- Client processes = tạo concurrency và làm phát sinh tranh chấp.
- Dashboard = trực quan hóa tác động của Semaphore.
- Demo `sync=0/1` = bằng chứng thực nghiệm quan trọng nhất.

---

## 9.3. Hai Semaphore phải có vai trò khác nhau

Không được sử dụng hai Semaphore chỉ để "cho đủ yêu cầu". Mỗi Semaphore phải giải quyết một vấn đề riêng.

### Counting Semaphore — `sem_rate_limit`

Mục đích:

> Giới hạn số process có thể đồng thời đi qua Gate.

Ví dụ:

```text
gate_limit = 3

Process 01 ──┐
Process 02 ──┤
Process 03 ──┼──► GATE ──► Critical Section
Process 04 ──┤
Process 05 ──┤
Process 06 ──┘
              WAIT
```

Nếu giá trị Semaphore bằng `3`, tại cùng một thời điểm tối đa 3 process được phép vượt qua Gate.

Luồng xử lý:

```c
sem_wait(sem_gate);

/* Process is inside the service gate */

...

sem_post(sem_gate);
```

### Binary Semaphore — `sem_mutex`

Mục đích:

> Đảm bảo chỉ một process tại một thời điểm được phép thực hiện thao tác đọc - sửa - ghi đối với dữ liệu tồn kho và Circular Log.

Luồng xử lý:

```c
sem_wait(sem_mutex);

/* Critical Section */
check tickets_left;
update tickets_left;
update successful_orders / failed_orders;
write circular log;

sem_post(sem_mutex);
```

---

# 10. DEMO BẮT BUỘC: SEMAPHORE ON vs OFF

Đây là phần quan trọng nhất để chứng minh yêu cầu:

> **Implement and Demo for Semaphores in IPC**

Hai kịch bản phải sử dụng **cùng một bộ dữ liệu đầu vào**.

### Bộ dữ liệu chuẩn

```text
Initial tickets : 5
Client processes: 30
Gate capacity   : 3
```

---

## 10.1. Kịch bản A — Semaphore OFF

Chạy:

```bash
./server -t 5 -g 3 -s 0
./client -n 30
```

Trong chế độ này, chương trình phải **cố tình không sử dụng Semaphore cho Critical Section** để tạo điều kiện quan sát Race Condition.

Để Race Condition dễ quan sát trong môi trường demo, có thể tạo một khoảng delay rất ngắn giữa bước đọc và bước ghi:

```text
READ tickets_left
       ↓
short delay
       ↓
CHECK tickets_left
       ↓
DECREMENT
       ↓
WRITE tickets_left
```

Mục tiêu của delay là khuếch đại cửa sổ tranh chấp trong thí nghiệm, không phải mô phỏng logic nghiệp vụ thực tế.

### Hiện tượng cần quan sát

Có thể xảy ra:

```text
tickets_left = 1

Process A đọc → 1
Process B đọc → 1
Process C đọc → 1

A quyết định mua được
B quyết định mua được
C quyết định mua được
```

Kết quả có thể dẫn tới:

- Over-selling.
- Số đơn thành công lớn hơn số vé ban đầu.
- Trạng thái tồn kho không nhất quán.
- Log có thể thể hiện các thao tác chồng lấn.
- Kết quả khác nhau giữa các lần chạy do scheduler.

> **Lưu ý:** Không được coi các con số như 12–18 vé hoặc `-7` là kết quả bắt buộc. Race Condition phụ thuộc timing, scheduler, CPU và cách workload được thiết kế. Điều bắt buộc là phải chứng minh được hiện tượng tranh chấp hoặc sự khác biệt về tính đúng đắn giữa hai chế độ.

---

## 10.2. Kịch bản B — Semaphore ON

Chạy:

```bash
./server -t 5 -g 3 -s 1
./client -n 30
```

Quy trình:

```text
Client
  ↓
sem_wait(sem_gate)
  ↓
Gate
  ↓
sem_wait(sem_mutex)
  ↓
Critical Section
  ↓
Check inventory
  ↓
Update inventory
  ↓
Write log
  ↓
sem_post(sem_mutex)
  ↓
sem_post(sem_gate)
```

Kết quả phải đảm bảo:

```text
Initial tickets = 5

Successful orders ≤ 5
tickets_left = 0
```

Nếu tất cả request đều thực hiện mua vé thì trạng thái kỳ vọng là:

```text
Successful orders = 5
Failed orders     = 25
tickets_left      = 0
```

Counting Semaphore đồng thời phải đảm bảo:

```text
max_active_clients ≤ 3
```

---

# 11. CƠ CHẾ KHUẾCH ĐẠI RACE CONDITION CHO DEMO

Race Condition có tính không xác định do lịch trình CPU. Vì vậy, để bài demo dễ tái hiện, project nên có một tùy chọn dành riêng cho test.

Ví dụ:

```bash
./server -t 5 -g 3 -s 0
./client -n 30
```

Khi `sync=0`, có thể chèn một delay ngắn trong Critical Section mô phỏng:

```text
read
   ↓
usleep(...)
   ↓
check
   ↓
write
```

Không nên dùng delay quá lớn vì sẽ làm sai bản chất của bài toán và khiến demo chậm.

Mục tiêu:

```text
WITHOUT SEMAPHORE
        ↓
Concurrent access
        ↓
Race Condition
        ↓
Inconsistent inventory
        ↓
Potential over-selling


WITH SEMAPHORE
        ↓
sem_wait()
        ↓
Critical Section
        ↓
Atomic logical operation
        ↓
Consistent inventory
        ↓
No over-selling
```

---

# 12. CHỈ SỐ ĐO LƯỜNG BẮT BUỘC TRONG DEMO

Để chứng minh Semaphore hoạt động bằng số liệu thay vì chỉ bằng lời nói, Shared Memory nên bổ sung các biến theo dõi:

```c
int active_clients;
int max_active_clients;
```

Có thể bổ sung thêm:

```c
long total_requests;
long successful_orders;
long failed_orders;
```

### Ý nghĩa

- `active_clients`: số process hiện đang ở trong Gate.
- `max_active_clients`: số process lớn nhất từng đồng thời ở trong Gate.
- `total_requests`: tổng request.
- `successful_orders`: số giao dịch thành công.
- `failed_orders`: số giao dịch thất bại.

Với:

```text
gate_limit = 3
```

kết quả phải chứng minh:

```text
max_active_clients <= 3
```

Nếu Dashboard hiển thị:

```text
ACTIVE IN GATE
       3 / 3

MAX CONCURRENCY
       3
```

thì hội đồng có thể trực tiếp quan sát tác dụng của Counting Semaphore.

---

# 13. MA TRẬN ĐÁNH GIÁ THEO YÊU CẦU "IMPLEMENT AND DEMO"

| Yêu cầu học phần | Cách project đáp ứng | Bằng chứng Demo |
|---|---|---|
| Implement Semaphore | POSIX `sem_open`, `sem_wait`, `sem_post` | Source code + terminal |
| Binary Semaphore | `sem_mutex` | Critical Section |
| Counting Semaphore | `sem_gate` | Gate limit = 3 |
| IPC | Shared Memory + Named Semaphore | `/dev/shm` + process |
| Multi-process | `fork()` trong client | 30 process |
| Synchronization | Mutex bảo vệ inventory/log | `sync=1` |
| Race Condition | Không khóa khi `sync=0` | Over-selling / inconsistency |
| Concurrency Control | Gate Semaphore | `max_active_clients <= 3` |
| Data Consistency | Critical Section | Chính xác 5 vé |
| Resource Cleanup | `sem_unlink`, `shm_unlink` | `ls /dev/shm` |
| Fault Handling | `SIGINT`, `SIGTERM` | Ctrl+C demo |
| Monitoring | JSON + Dashboard | Browser UI |
| Audit | Circular Buffer | Real-time log |

---

# 14. KỊCH BẢN BẢO VỆ TRƯỚC HỘI ĐỒNG

Thứ tự demo nên được thực hiện như sau:

### Bước 1 — Giới thiệu vấn đề

```text
30 concurrent clients
        ↓
5 tickets
        ↓
Multiple processes access shared inventory
        ↓
Race Condition
```

### Bước 2 — Giới thiệu IPC

```text
Client processes
       │
       ├── Shared Memory
       │
       ├── Counting Semaphore
       │
       └── Binary Semaphore
```

### Bước 3 — Demo Semaphore OFF

```bash
./server -t 5 -g 3 -s 0
./client -n 30
```

Cho hội đồng thấy Race Condition / kết quả không đảm bảo.

### Bước 4 — Demo Semaphore ON

```bash
./server -t 5 -g 3 -s 1
./client -n 30
```

Chứng minh:

```text
Successful orders = 5
tickets_left      = 0
max_active_clients <= 3
```

### Bước 5 — Giải thích hai Semaphore

```text
Counting Semaphore
→ "Có bao nhiêu process được vào?"

Binary Semaphore
→ "Process nào được sửa dữ liệu tại thời điểm này?"
```

### Bước 6 — Chứng minh cleanup

Nhấn:

```text
Ctrl+C
```

Sau đó:

```bash
ls /dev/shm
```

Chứng minh resource đã được thu hồi.

### Bước 7 — Kết luận

```text
Semaphore solves synchronization problems.
Shared Memory provides the shared IPC data space.
Counting Semaphore controls concurrency.
Binary Semaphore protects critical data.
Without synchronization → Race Condition.
With synchronization → Data Consistency.
```

---

# 15. PHẠM VI DỰ ÁN: CORE VS EXTENSION

Để tránh đồ án bị đánh giá là "làm quá nhiều nhưng không đi sâu", chia phạm vi thành hai lớp.

## CORE — BẮT BUỘC

```text
POSIX Semaphore
        +
Shared Memory
        +
Multi-process
        +
Critical Section
        +
Race Condition
        +
Semaphore ON/OFF Demo
        +
Resource Cleanup
```

Đây là phần quyết định project có đáp ứng yêu cầu môn học hay không.

## EXTENSION — TĂNG GIÁ TRỊ SẢN PHẨM

```text
Circular Log Buffer
        +
JSON Snapshot
        +
Web Dashboard
        +
Process Visualizer
        +
Real-time Audit Log
        +
Valgrind
        +
Automated Demo Scripts
```

Các thành phần Extension giúp sản phẩm trực quan và chuyên nghiệp hơn nhưng **không được thay thế phần CORE**.

---

# 16. TIÊU CHÍ "ĐẠT CHUẨN SẢN PHẨM MÔN HỌC"

Project được xem là đạt chuẩn khi thỏa mãn toàn bộ các điều kiện sau:

- [ ] Có ít nhất hai binary độc lập: `server` và `client`.
- [ ] Có POSIX Named Semaphore.
- [ ] Có Binary Semaphore.
- [ ] Có Counting Semaphore.
- [ ] Có Shared Memory IPC.
- [ ] Có ít nhất 30 client processes trong bài demo chuẩn.
- [ ] Có giới hạn Gate bằng 3.
- [ ] Có bài test 5 tickets.
- [ ] Có chế độ Semaphore ON/OFF.
- [ ] Có thể quan sát sự khác biệt giữa hai chế độ.
- [ ] Có Critical Section rõ ràng.
- [ ] Có Race Condition demonstration.
- [ ] Có đo `active_clients` / `max_active_clients`.
- [ ] Có Circular Log Buffer.
- [ ] Có signal handling.
- [ ] Có cleanup bằng `sem_unlink()` và `shm_unlink()`.
- [ ] Có Makefile.
- [ ] Có script demo.
- [ ] Có README.
- [ ] Có Dashboard trực quan nếu triển khai phần Extension.
- [ ] Có thể giải thích `shm_open()`, `ftruncate()`, `mmap()`.
- [ ] Có thể giải thích `sem_wait()` và `sem_post()`.
- [ ] Có thể giải thích Race Condition ở mức thao tác đọc-sửa-ghi.
- [ ] Có thể chứng minh resource cleanup sau Ctrl+C.

---

# 17. KẾT LUẬN ĐẶC TẢ

Project **SyncGate** được định hướng là một ứng dụng thực tế để trình diễn các nguyên lý của:

- Inter-Process Communication (IPC).
- POSIX Shared Memory.
- POSIX Semaphores.
- Process Synchronization.
- Mutual Exclusion.
- Counting / Concurrency Control.
- Race Condition.
- Resource Management.

Yêu cầu gốc:

> **Implement and Demo for Semaphores in IPC**

được xem là **CORE REQUIREMENT** của toàn bộ dự án.

SyncGate, Circular Buffer, JSON API và Web Dashboard là các lớp ứng dụng/extension nhằm làm cho kết quả dễ quan sát và có tính sản phẩm hơn.

**Thông điệp chính của project:**

```text
SHARED MEMORY
     +
SEMAPHORE
     +
MULTI-PROCESS
     ↓
IPC SYNCHRONIZATION
     ↓
RACE CONDITION DEMO
     ↓
SAFE CONCURRENT SYSTEM
```

Mục tiêu cuối cùng là chứng minh bằng **source code + terminal + số liệu + dashboard** rằng Semaphore không chỉ được khai báo, mà thực sự được **implement, sử dụng và demo trong một hệ thống IPC đa tiến trình**.
