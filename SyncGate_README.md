# SyncGate

> **A POSIX IPC-Based Concurrent Resource Management System**

SyncGate là hệ thống đa tiến trình được xây dựng nhằm **hiện thực và minh họa cơ chế đồng bộ hóa tiến trình trong IPC** bằng **POSIX Semaphore** và **POSIX Shared Memory**.

Project sử dụng bài toán mô phỏng **đặt tài nguyên đồng thời** để tạo ra tình huống nhiều process cùng truy cập và cập nhật một vùng dữ liệu dùng chung. Qua đó, hệ thống cho phép quan sát trực tiếp sự khác biệt giữa **Synchronization ON** và **Synchronization OFF**.

---

## 1. Mục tiêu

SyncGate được thiết kế để đáp ứng yêu cầu:

**Implement and Demo for Semaphores in IPC**

Các mục tiêu chính:

- Hiện thực **POSIX Shared Memory** bằng `shm_open()`, `ftruncate()` và `mmap()`.
- Hiện thực **Binary Semaphore** để bảo vệ critical section.
- Hiện thực **Counting Semaphore** để giới hạn số process được phép đồng thời đi qua resource gate.
- Tạo nhiều process bằng `fork()` để tạo tải đồng thời.
- Minh họa **race condition** khi thao tác trên shared resource không được bảo vệ.
- So sánh hành vi giữa `sync=1` và `sync=0`.
- Ghi lại lịch sử hoạt động của các process trong circular log buffer.
- Xử lý `SIGINT` / `SIGTERM` để giải phóng IPC resources một cách an toàn.
- Kiểm tra memory/resource leak và xác minh cleanup sau khi chương trình kết thúc.

---

## 2. Core Technology

| Thành phần | Công nghệ |
|---|---|
| Language | C99 |
| IPC | POSIX Shared Memory |
| Synchronization | POSIX Semaphore |
| Process Model | `fork()` + `waitpid()` |
| Shared Memory | `shm_open()` + `ftruncate()` + `mmap()` |
| Semaphore API | `sem_open()` / `sem_wait()` / `sem_post()` |
| Signal Handling | `sigaction()` |
| Build | GNU Make |
| Testing | Valgrind + shell scripts |
| Environment | Linux Ubuntu 20.04 / 22.04 LTS |
| Virtualization | VirtualBox hoặc WSL2 |

---

## 3. Architecture

```text
                         ┌──────────────────────┐
                         │       SERVER         │
                         │  Resource Manager    │
                         └──────────┬───────────┘
                                    │
                  Creates / Manages IPC Resources
                                    │
             ┌──────────────────────┼──────────────────────┐
             │                      │                      │
             ▼                      ▼                      ▼
     ┌───────────────┐      ┌───────────────┐      ┌───────────────┐
     │ Shared Memory │      │ Counting Sem.  │      │ Binary Sem.   │
     │ SystemState   │      │   sem_gate     │      │   sem_mutex   │
     └───────┬───────┘      └───────┬───────┘      └───────┬───────┘
             │                      │                      │
             └──────────────────────┼──────────────────────┘
                                    │
                                    ▼
                         ┌──────────────────────┐
                         │       CLIENT         │
                         │   Load Generator     │
                         └──────────┬───────────┘
                                    │
                                  fork()
                                    │
              ┌─────────────────────┼─────────────────────┐
              ▼                     ▼                     ▼
          Process 1             Process 2             Process N
              │                     │                     │
              └─────────────────────┼─────────────────────┘
                                    ▼
                            Concurrent Requests
```

### Vai trò

**Server**
- Tạo và khởi tạo Shared Memory.
- Tạo và khởi tạo các named semaphore.
- Thiết lập số lượng resource ban đầu.
- Theo dõi trạng thái hệ thống.
- Xử lý signal.
- Cleanup và unlink IPC resources.

**Client**
- Kết nối tới IPC resources đã được server tạo.
- Tạo nhiều process bằng `fork()`.
- Thực hiện các transaction đồng thời.
- Đọc/ghi shared state.
- Ghi kết quả và log.
- Chờ toàn bộ child process bằng `waitpid()`.

---

## 4. IPC Resources

### Shared Memory

Tên:

```text
/shm_ticket_service
```

Shared memory chứa trạng thái hệ thống:

```c
SystemState
```

Các thông tin chính:

- `total_capacity`
- `tickets_left`
- `successful_orders`
- `failed_orders`
- `active_clients`
- `max_active_clients`
- `total_requests`
- `log_head`
- circular log buffer

Shared Memory cho phép nhiều process truy cập cùng một vùng dữ liệu mà không cần truyền dữ liệu qua pipe/socket.

### Binary Semaphore

Tên:

```text
/sem_ticket_mutex
```

Vai trò: **Mutual Exclusion**.

Semaphore này có giá trị ban đầu `1` và bảo vệ critical section:

```text
read tickets_left
        ↓
check availability
        ↓
decrement inventory
        ↓
update counters
        ↓
write log
```

### Counting Semaphore

Tên:

```text
/sem_ticket_gate
```

Vai trò: **Concurrency Limiter**.

Nếu gate limit là `3`, tối đa 3 process có thể đồng thời nằm trong vùng service được giới hạn.

Metric:

```text
max_active_clients <= gate_limit
```

được sử dụng để chứng minh counting semaphore thực sự hoạt động.

---

## 5. Transaction Flow

Khi synchronization được bật:

```text
Client Process
      │
      ▼
sem_wait(sem_gate)
      │
      ▼
Enter Gate
      │
      ▼
sem_wait(sem_mutex)
      │
      ▼
Critical Section
      │
      ├── Check tickets
      ├── Update inventory
      ├── Update counters
      └── Write log
      │
      ▼
sem_post(sem_mutex)
      │
      ▼
sem_post(sem_gate)
      │
      ▼
Process Exit
```

Pseudo-code:

```c
sem_wait(sem_gate);
sem_wait(sem_mutex);

/* Critical Section */
if (tickets_left > 0) {
    tickets_left--;
    successful_orders++;
} else {
    failed_orders++;
}

/* Write audit log */

sem_post(sem_mutex);
sem_post(sem_gate);
```

---

## 6. Synchronization OFF

`sync=0` dùng để tạo baseline không đồng bộ hóa phục vụ demo race condition.

```text
Process A                 Process B
    │                         │
    ├── Read tickets = 1      │
    │                         ├── Read tickets = 1
    │                         │
    ├── Calculate 1 - 1       │
    │                         ├── Calculate 1 - 1
    │                         │
    ├── Write 0              │
    │                         ├── Write 0
    │                         │
    ▼                         ▼
        Lost Update / Race Condition
```

Kết quả của race condition là **không xác định**, phụ thuộc timing và scheduler; không nên cam kết một số lượng oversell cố định.

---

## 7. Project Structure

```text
SyncGate/
│
├── Makefile
├── include/
│   └── common.h
├── src/
│   ├── server.c
│   ├── client.c
│   └── utils.c
├── scripts/
│   ├── run_sync_demo.sh
│   └── run_unsync_demo.sh
├── ui/
│   ├── index.html
│   ├── css/
│   │   └── dashboard.css
│   └── js/
│       └── app.js
├── README.md
├── COURSEWORK_PROJECT_SPEC.md
├── ARCHITECTURE.md
├── IMPLEMENTATION_PLAN.md
└── TESTING_AND_DEMO.md
```

---

## 8. Build

```bash
cd SyncGate
make
```

Executable:

```text
bin/
├── server
└── client
```

Clean build:

```bash
make clean
```

---

## 9. Run Server

Ví dụ hệ thống có 5 resources, gate limit 3 và synchronization ON:

```bash
./bin/server -t 5 -g 3 -s 1
```

| Option | Ý nghĩa |
|---|---|
| `-t` | Tổng số resource/ticket |
| `-g` | Counting semaphore limit |
| `-s` | Synchronization `1=ON`, `0=OFF` |

---

## 10. Run Client

Mở terminal khác:

```bash
./bin/client -n 30
```

`-n 30` tạo 30 concurrent worker processes.

Với:

```text
Initial tickets = 5
Requests        = 30
Sync            = ON
```

kỳ vọng logic:

```text
Successful orders = 5
Failed orders     = 25
Tickets left      = 0
Max active        <= 3
```

---

## 11. Demo Semaphore

### Counting Semaphore

```bash
./bin/server -t 5 -g 3 -s 1
./bin/client -n 30
```

Quan sát `max_active_clients <= 3` để chứng minh concurrency limiter.

### Binary Semaphore

Binary semaphore bảo vệ phần:

```text
Inventory Read/Modify/Write
```

Mutex đảm bảo các transaction cập nhật shared state theo từng critical section.

### Synchronization OFF

```bash
./bin/server -t 5 -g 3 -s 0
./bin/client -n 30
```

Dùng để quan sát hành vi không đồng bộ hóa và race condition.

---

## 12. Expected Comparison

| Metric | Sync ON | Sync OFF |
|---|---:|---:|
| Semaphore protection | Có | Không |
| Race condition | Được ngăn chặn | Có thể xảy ra |
| Inventory consistency | Đảm bảo | Không đảm bảo |
| Successful orders | Không vượt inventory | Có thể bất thường |
| `max_active_clients` | ≤ gate limit | Không đảm bảo |
| Resource safety | Có | Baseline thử nghiệm |

> Kết quả Sync OFF phụ thuộc timing và scheduler.

---

## 13. Circular Audit Log

SyncGate duy trì circular buffer để ghi lại các event gần nhất.

Một event có thể chứa:

```text
timestamp
pid
action
remaining_tickets
```

Các action tiêu biểu:

```text
ENTER_GATE
ACQUIRE_LOCK
BOOK_SUCCESS
OUT_OF_STOCK
RELEASE_LOCK
EXIT_GATE
```

Ví dụ:

```text
[12:31:05.201] PID=4210 ENTER_GATE       remaining=5
[12:31:05.203] PID=4210 ACQUIRE_LOCK     remaining=5
[12:31:05.204] PID=4210 BOOK_SUCCESS     remaining=4
[12:31:05.205] PID=4210 RELEASE_LOCK     remaining=4
[12:31:05.206] PID=4210 EXIT_GATE        remaining=4
```

---

## 14. Signal Handling & Cleanup

Server xử lý:

```text
SIGINT
SIGTERM
```

Khi nhấn `Ctrl + C`, server thực hiện graceful cleanup:

```text
munmap()
close()
sem_close()
sem_unlink()
shm_unlink()
```

Kiểm tra:

```bash
ls -la /dev/shm
```

Không được còn resource IPC do SyncGate tạo.

> `SIGKILL` (`kill -9`) không thể được bắt bằng signal handler.

---

## 15. Testing

Tài liệu kiểm thử chi tiết nằm tại `TESTING_AND_DEMO.md`.

Các nhóm test:

```text
1. Server startup
2. Client connection
3. Multi-process execution
4. Synchronization ON
5. Synchronization OFF
6. Binary semaphore
7. Counting semaphore
8. Shared Memory verification
9. Signal handling
10. Cleanup
11. Invalid arguments
12. fork() failure handling
13. Valgrind
14. Circular log
15. JSON/dashboard
```

---

## 16. Valgrind

```bash
valgrind --leak-check=full ./bin/server -t 5 -g 3 -s 1
valgrind --leak-check=full ./bin/client -n 30
```

IPC resource cleanup cần được kiểm tra riêng bằng:

```bash
ls -la /dev/shm
```

Valgrind không thay thế cho việc kiểm tra `shm_unlink()` và `sem_unlink()`.

---

## 17. Dashboard Extension

Dashboard là phần mở rộng, không thay thế Semaphore/IPC core.

Có thể hiển thị:

```text
┌──────────────────────────────────────────────┐
│                  SYNCGATE                    │
├──────────────────────────────────────────────┤
│ Inventory        ███████████░░░  4 / 5       │
│ Gate Occupancy   ██████░░░░░░░  2 / 3       │
│                                              │
│ Success              1                       │
│ Failed               0                       │
│ Active Processes     2                       │
│ Max Active           3                       │
├──────────────────────────────────────────────┤
│ Audit Log                                    │
│ PID 4210  BOOK_SUCCESS                       │
│ PID 4211  ENTER_GATE                         │
│ PID 4212  OUT_OF_STOCK                       │
└──────────────────────────────────────────────┘
```

UI chỉ đóng vai trò quan sát dữ liệu và không truy cập trực tiếp `/dev/shm`.

---

## 18. Documentation

- `COURSEWORK_PROJECT_SPEC.md` — đặc tả coursework, yêu cầu kỹ thuật và tiêu chí nghiệm thu.
- `ARCHITECTURE.md` — kiến trúc hệ thống, process architecture, IPC resources và transaction lifecycle.
- `IMPLEMENTATION_PLAN.md` — lộ trình hiện thực từ `common.h` đến testing và hardening.
- `TESTING_AND_DEMO.md` — kịch bản test, demo Semaphore, race condition, cleanup và Valgrind.

---

## 19. Development Principle

```text
Semaphore = CORE
Shared Memory = IPC DATA CHANNEL
fork() = CONCURRENCY GENERATOR
Server/Client = PROCESS ARCHITECTURE
Dashboard = OBSERVABILITY EXTENSION
```

Project không chỉ khai báo semaphore mà phải **hiện thực và chứng minh tác dụng của semaphore bằng thực nghiệm**.

---

## 20. Final Acceptance Criteria

- [ ] `server` và `client` là hai binary độc lập.
- [ ] Shared Memory được tạo bằng POSIX API.
- [ ] Binary semaphore được hiện thực và sử dụng trong critical section.
- [ ] Counting semaphore được hiện thực và giới hạn concurrency.
- [ ] Client tạo nhiều process bằng `fork()`.
- [ ] Có demo `sync=1`.
- [ ] Có demo `sync=0`.
- [ ] Có thể quan sát race-condition baseline.
- [ ] Có `active_clients` và `max_active_clients`.
- [ ] `max_active_clients <= gate_limit` khi synchronization hoạt động.
- [ ] Có circular audit log.
- [ ] Server xử lý `SIGINT` / `SIGTERM`.
- [ ] Shared Memory được unlink khi cleanup.
- [ ] Named semaphore được unlink khi cleanup.
- [ ] Có kiểm thử invalid arguments.
- [ ] Có kiểm thử fork failure.
- [ ] Có kiểm tra bằng Valgrind.
- [ ] Dashboard, nếu triển khai, chỉ là extension.
- [ ] Tài liệu demo giải thích rõ vai trò của từng semaphore.

---

## 21. Quick Start

```bash
# Build
make

# Terminal 1
./bin/server -t 5 -g 3 -s 1

# Terminal 2
./bin/client -n 30

# Stop server
Ctrl+C

# Verify IPC cleanup
ls -la /dev/shm
```

---

## 22. Project Identity

**Project:** SyncGate

**Full title:**

> **SyncGate — A POSIX IPC-Based Concurrent Resource Management System**

**Coursework focus:**

> **Implement and Demo for Semaphores in IPC**

**Core concepts:**

```text
POSIX Semaphore
        +
POSIX Shared Memory
        +
Multi-Process Concurrency
        +
Race Condition Demonstration
```

---

## License

Academic coursework / educational project.
