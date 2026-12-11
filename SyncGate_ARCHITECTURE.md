# ARCHITECTURE.md

# SyncGate — System Architecture

## 1. Purpose

Tài liệu này mô tả kiến trúc kỹ thuật của project **SyncGate**, với yêu cầu cốt lõi:

> **Implement and Demo for Semaphores in IPC**

Project sử dụng:

- C99.
- POSIX IPC.
- POSIX Named Semaphore.
- POSIX Shared Memory.
- Multi-process với `fork()`.
- Signal handling.
- Circular Log Buffer.
- Web Dashboard ở lớp Extension.

**Nguyên tắc:** Semaphore là trọng tâm. SyncGate là bài toán thực tế dùng để chứng minh tác dụng của synchronization.

---

# 2. High-Level Architecture

```text
                         ┌─────────────────────────┐
                         │         SERVER          │
                         │        server.c         │
                         │                         │
                         │ getopt configuration    │
                         │ Signal handling         │
                         │ Resource lifecycle      │
                         └────────────┬────────────┘
                                      │
             ┌────────────────────────┼────────────────────────┐
             │                        │                        │
             ▼                        ▼                        ▼
      POSIX Shared Memory       Counting Semaphore       Binary Semaphore
      /dev/shm/...              sem_rate_limit           sem_mutex
             │                        │                        │
             └────────────────────────┼────────────────────────┘
                                      │
                                      ▼
                         ┌─────────────────────────┐
                         │         CLIENT          │
                         │        client.c         │
                         │                         │
                         │ shm_open()              │
                         │ mmap()                  │
                         │ sem_open()              │
                         │ fork() × N              │
                         └────────────┬────────────┘
                                      │
                    ┌─────────────────┼─────────────────┐
                    ▼                 ▼                 ▼
                Client 1          Client 2          Client N
                    │                 │                 │
                    └─────────────────┼─────────────────┘
                                      ▼
                              sem_wait(gate)
                                      │
                                      ▼
                                  GATE LIMIT
                                  max = 3
                                      │
                                      ▼
                              sem_wait(mutex)
                                      │
                                      ▼
                              CRITICAL SECTION
                                      │
                         ┌────────────┴────────────┐
                         ▼                         ▼
                     SUCCESS                    FAILURE
                         │                         │
                         └────────────┬────────────┘
                                      ▼
                              Shared Memory Log
                                      │
                                      ▼
                               JSON Snapshot
                                      │
                                      ▼
                               Web Dashboard
```

---

# 3. Process Architecture

## 3.1. `server`

`server` là binary độc lập chịu trách nhiệm:

1. Parse command-line arguments.
2. Tạo Shared Memory.
3. Thiết lập kích thước Shared Memory.
4. Map Shared Memory vào address space.
5. Tạo Named Semaphores.
6. Khởi tạo `SystemState`.
7. Theo dõi hệ thống.
8. Xuất snapshot JSON.
9. Xử lý `SIGINT` và `SIGTERM`.
10. Cleanup toàn bộ IPC resources.

Server **không fork client processes**.

---

## 3.2. `client`

`client` là binary độc lập chịu trách nhiệm:

1. Mở Shared Memory đã tồn tại.
2. Map Shared Memory.
3. Mở các Named Semaphores.
4. Nhận số lượng request từ `-n`.
5. Sử dụng `fork()` để tạo các process client.
6. Thực hiện transaction.
7. Ghi kết quả vào Shared Memory.
8. Chờ toàn bộ child processes kết thúc.
9. Đóng resources.

---

# 4. IPC Resource Design

## 4.1. Shared Memory

Tên mặc định:

```c
#define SHM_BACKING_NAME "/shm_ticket_service"
```

Các thao tác:

```text
shm_open()
    ↓
ftruncate()
    ↓
mmap()
    ↓
access SystemState
    ↓
munmap()
    ↓
shm_unlink()
```

Shared Memory chứa toàn bộ trạng thái dùng chung.

---

## 4.2. Counting Semaphore

Tên:

```c
#define SEM_GATE_NAME "/sem_ticket_gate"
```

Giá trị khởi tạo:

```text
gate_limit
```

Ví dụ:

```text
-g 3
```

→ Semaphore bắt đầu với giá trị `3`.

Mục đích:

> Không cho phép quá 3 process cùng ở trong Gate.

Flow:

```text
Client
  ↓
sem_wait(gate)
  ↓
active_clients++
  ↓
service
  ↓
active_clients--
  ↓
sem_post(gate)
```

---

## 4.3. Binary Semaphore

Tên:

```c
#define SEM_MUTEX_NAME "/sem_ticket_mutex"
```

Giá trị khởi tạo:

```text
1
```

Mục đích:

> Bảo vệ Critical Section.

Flow:

```text
sem_wait(mutex)
       ↓
check tickets_left
       ↓
update inventory
       ↓
update counters
       ↓
write log
       ↓
sem_post(mutex)
```

---

# 5. Shared Memory Data Model

## `LogEvent`

```c
typedef struct {
    long long timestamp;
    pid_t pid;
    char action[32];
    int remaining_tickets;
} LogEvent;
```

Timestamp được lưu ở độ phân giải microsecond.

---

## `SystemState`

Thiết kế tối thiểu:

```c
typedef struct {
    int is_active;
    int sync_enabled;

    int total_capacity;
    int tickets_left;

    int successful_orders;
    int failed_orders;

    int active_clients;
    int max_active_clients;

    long total_requests;

    int log_head;

    LogEvent logs[LOG_BUFFER_SIZE];
} SystemState;
```

Các biến `active_clients` và `max_active_clients` phục vụ việc chứng minh Counting Semaphore hoạt động.

---

# 6. Critical Section

Critical Section là đoạn code xử lý inventory và log.

```text
                 ┌─────────────────────┐
                 │     sem_wait()      │
                 │       mutex         │
                 └──────────┬──────────┘
                            ↓
                    Read inventory
                            ↓
                     Check > 0
                            ↓
                     Decrement
                            ↓
                    Update counters
                            ↓
                       Write log
                            ↓
                 ┌──────────┴──────────┐
                 │     sem_post()      │
                 │       mutex         │
                 └─────────────────────┘
```

Toàn bộ thao tác đọc → kiểm tra → sửa → ghi phải được bảo vệ khi `sync_enabled = 1`.

---

# 7. Semaphore ON / OFF

## `sync = 0`

Không dùng Semaphore để bảo vệ Critical Section.

```text
Process A ──┐
Process B ──┼──► Shared tickets_left
Process C ──┘
                  │
                  ▼
             Race Condition
```

Để dễ quan sát trong demo, có thể sử dụng một `usleep()` rất ngắn giữa bước đọc và ghi trong chế độ test.

---

## `sync = 1`

```text
Process A ──► sem_wait(mutex) ──► Critical Section
Process B ──► WAIT
Process C ──► WAIT
```

Chỉ một process được sửa inventory tại một thời điểm.

---

# 8. Transaction Lifecycle

Transaction chuẩn:

```text
START
  │
  ▼
Request
  │
  ▼
Acquire Gate
  │
  ├── sync=1 → sem_wait(gate)
  │
  ▼
Enter Gate
  │
  ▼
Acquire Mutex
  │
  ├── sync=1 → sem_wait(mutex)
  │
  ▼
Critical Section
  │
  ├── tickets_left > 0
  │       │
  │       ├── YES → tickets_left--
  │       │          successful_orders++
  │       │          BOOK_SUCCESS
  │       │
  │       └── NO → failed_orders++
  │                  OUT_OF_STOCK
  │
  ▼
Release Mutex
  │
  ▼
Release Gate
  │
  ▼
END
```

---

# 9. Circular Log Buffer

Circular Buffer dùng để lưu `M` event gần nhất.

```text
logs[0]
logs[1]
logs[2]
...
logs[M-1]
```

Khi tới cuối:

```text
M-1 → 0
```

`log_head` là vị trí tiếp theo cần ghi.

Mỗi event nên chứa:

```text
timestamp
PID
action
remaining_tickets
```

Các action đề xuất:

```text
ENTER_GATE
ACQUIRE_LOCK
BOOK_SUCCESS
OUT_OF_STOCK
RELEASE_LOCK
EXIT_GATE
```

---

# 10. Resource Lifecycle

## Server startup

```text
START
 ↓
parse arguments
 ↓
shm_open(O_CREAT | O_EXCL | O_RDWR)
 ↓
ftruncate()
 ↓
mmap()
 ↓
sem_open(gate)
 ↓
sem_open(mutex)
 ↓
initialize state
 ↓
RUNNING
```

## Server shutdown

```text
SIGINT / SIGTERM
        ↓
set is_active = 0
        ↓
munmap()
        ↓
close(shm_fd)
        ↓
sem_close()
        ↓
sem_unlink()
        ↓
shm_unlink()
        ↓
EXIT
```

---

# 11. Signal Handling

Server phải xử lý:

```c
SIGINT
SIGTERM
```

Handler chỉ nên thay đổi một cờ an toàn cho signal, ví dụ:

```c
volatile sig_atomic_t g_shutdown = 0;
```

Sau đó main loop phát hiện cờ và thực hiện cleanup.

Không nên thực hiện toàn bộ thao tác phức tạp như `printf()`, `free()`, `sem_unlink()` trực tiếp bên trong signal handler.

---

# 12. Error Handling

Các system calls phải được kiểm tra lỗi:

```text
shm_open()
ftruncate()
mmap()
sem_open()
sem_wait()
sem_post()
fork()
waitpid()
munmap()
close()
```

Khi một bước khởi tạo thất bại, phải cleanup các resources đã tạo trước đó.

Ví dụ:

```text
shm_open OK
ftruncate OK
mmap FAILED

→ munmap không cần gọi
→ close(shm_fd)
→ shm_unlink()
→ exit
```

---

# 13. Dashboard Architecture

Dashboard là Extension.

```text
Shared Memory
      ↓
server
      ↓
JSON snapshot
      ↓
ui/app.js polling
      ↓
DOM update
```

Dashboard không được truy cập trực tiếp `/dev/shm`.

UI chỉ đọc dữ liệu đã được server xuất ra dạng JSON.

Các thành phần:

```text
Inventory Progress
Gate Occupancy
Process Pool
Audit Log
System Status
```

---

# 14. Architectural Principles

Project phải tuân thủ:

1. `server` và `client` là hai binary độc lập.
2. Không tạo server/client bằng một `main()` duy nhất.
3. Semaphore là cơ chế synchronization chính.
4. Shared Memory là kênh dữ liệu IPC.
5. Counting Semaphore và Binary Semaphore có vai trò khác nhau.
6. Critical Section phải được xác định rõ.
7. Có chế độ đối chứng `sync=0`.
8. Có chế độ chính xác `sync=1`.
9. Signal handling phải an toàn.
10. IPC resources phải được cleanup.
