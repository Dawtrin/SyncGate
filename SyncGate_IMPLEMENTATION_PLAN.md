# IMPLEMENTATION_PLAN.md

# SyncGate — Implementation Plan

## 1. Mục tiêu

Triển khai project theo từng phase nhỏ để đảm bảo:

- Build được ở mọi phase.
- Không viết toàn bộ code một lần.
- Kiểm tra Semaphore trước khi làm UI.
- Có thể debug từng module độc lập.
- Luôn giữ đúng yêu cầu gốc: **Implement and Demo for Semaphores in IPC**.

---

# 2. Project Structure

Mục tiêu cuối:

```text
syncgate/
├── Makefile
├── COURSEWORK_PROJECT_SPEC.md
├── ARCHITECTURE.md
├── IMPLEMENTATION_PLAN.md
├── TESTING_AND_DEMO.md
├── README.md
│
├── include/
│   └── common.h
│
├── src/
│   ├── server.c
│   ├── client.c
│   └── utils.c
│
├── bin/
│   ├── server
│   └── client
│
├── ui/
│   ├── index.html
│   ├── css/
│   │   └── dashboard.css
│   └── js/
│       └── app.js
│
└── scripts/
    ├── run_sync_demo.sh
    └── run_unsync_demo.sh
```

---

# 3. Phase 0 — Environment

## Goal

Đảm bảo môi trường Linux có đầy đủ compiler và tools.

### Checklist

- [ ] Ubuntu 20.04/22.04 hoặc WSL2.
- [ ] GCC.
- [ ] Make.
- [ ] POSIX development libraries.
- [ ] Valgrind.
- [ ] Git.
- [ ] Python hoặc HTTP server đơn giản nếu cần chạy Dashboard.

Kiểm tra:

```bash
gcc --version
make --version
valgrind --version
```

---

# 4. Phase 1 — Shared Data Contract

## File

```text
include/common.h
```

### Implement

- [ ] `SHM_BACKING_NAME`
- [ ] `SEM_MUTEX_NAME`
- [ ] `SEM_GATE_NAME`
- [ ] `LOG_BUFFER_SIZE`
- [ ] `LogEvent`
- [ ] `SystemState`
- [ ] event/action constants
- [ ] shared configuration constants

### Required state

```text
is_active
sync_enabled
total_capacity
tickets_left
successful_orders
failed_orders
active_clients
max_active_clients
total_requests
log_head
logs[]
```

### Validation

Compile header through a minimal test program.

---

# 5. Phase 2 — Utilities

## File

```text
src/utils.c
```

### Implement

- [ ] Microsecond timestamp.
- [ ] Circular log writer.
- [ ] Action-to-string helper nếu cần.
- [ ] JSON snapshot writer.
- [ ] Error formatting helper nếu cần.

### Log function

Concept:

```c
void log_event(SystemState *state,
               pid_t pid,
               const char *action);
```

### Important

Nếu nhiều process cùng gọi `log_event()`, function này phải được gọi bên trong Binary Semaphore Critical Section khi synchronization được bật.

---

# 6. Phase 3 — Makefile

## File

```text
Makefile
```

### Targets

```text
all
server
client
clean
run
sync-demo
unsync-demo
valgrind
```

Build command:

```bash
make
```

Expected:

```text
bin/server
bin/client
```

### Compiler

Nên sử dụng:

```text
-std=c99
-Wall
-Wextra
-Wpedantic
-g
```

Có thể dùng thêm:

```text
-O0
```

trong giai đoạn demo Race Condition để dễ quan sát.

Link POSIX libraries tùy hệ thống, ví dụ:

```text
-lpthread
```

---

# 7. Phase 4 — Server Resource Initialization

## File

```text
src/server.c
```

### Step 1 — Parse arguments

Implement:

```text
-t tickets
-g gate_limit
-s sync
```

Ví dụ:

```bash
./bin/server -t 5 -g 3 -s 1
```

### Step 2 — Shared Memory

Implement:

```c
shm_open()
ftruncate()
mmap()
```

### Step 3 — Initialize state

```text
total_capacity = tickets
tickets_left = tickets
successful_orders = 0
failed_orders = 0
active_clients = 0
max_active_clients = 0
total_requests = 0
log_head = 0
is_active = 1
sync_enabled = sync
```

### Step 4 — Semaphore

Create:

```c
sem_open(SEM_GATE_NAME, ...)
sem_open(SEM_MUTEX_NAME, ...)
```

Initial values:

```text
gate = gate_limit
mutex = 1
```

### Step 5 — Signal handling

Register:

```text
SIGINT
SIGTERM
```

### Step 6 — Main loop

Server phải:

- Giữ resources sống.
- Theo dõi `is_active`.
- Xuất JSON snapshot định kỳ.
- Không tự fork client.

---

# 8. Phase 5 — Client Resource Connection

## File

```text
src/client.c
```

### Implement

- [ ] Parse `-n`.
- [ ] `shm_open()` không có `O_CREAT`.
- [ ] `mmap()`.
- [ ] `sem_open(gate)`.
- [ ] `sem_open(mutex)`.

Ví dụ:

```bash
./bin/client -n 30
```

---

# 9. Phase 6 — Multi-Process Generator

Client tạo:

```text
N = 30
```

process con bằng:

```c
fork()
```

Parent phải lưu PID nếu cần và sử dụng:

```c
waitpid()
```

để chờ toàn bộ child.

Không để zombie processes.

### Checklist

- [ ] fork success/failure được kiểm tra.
- [ ] Parent chờ children.
- [ ] Child kết thúc bằng `_exit()` khi phù hợp.
- [ ] Không fork vô hạn.
- [ ] Không để zombie.

---

# 10. Phase 7 — Transaction Without Synchronization

Đây là phase quan trọng để xây dựng baseline.

Với:

```text
sync = 0
```

không sử dụng Semaphore để bảo vệ inventory.

Transaction:

```text
read tickets_left
      ↓
short test delay
      ↓
check
      ↓
update tickets_left
      ↓
update counters
```

Mục tiêu:

> Tạo điều kiện quan sát Race Condition.

Không được coi Over-selling là "tính năng". Đây là kết quả lỗi được tạo ra có chủ đích để phục vụ thí nghiệm.

---

# 11. Phase 8 — Binary Semaphore

Bật:

```text
sync = 1
```

Transaction:

```c
sem_wait(sem_mutex);

/* Critical Section */

sem_post(sem_mutex);
```

Critical Section bao gồm:

```text
check inventory
update inventory
update success/failure counters
write log
```

### Validation

Với:

```text
tickets = 5
clients = 30
```

phải có:

```text
successful_orders <= 5
tickets_left >= 0
```

Nếu mọi request đều mua một vé:

```text
successful_orders = 5
failed_orders = 25
tickets_left = 0
```

---

# 12. Phase 9 — Counting Semaphore

Implement:

```c
sem_wait(sem_gate);
```

trước khi vào Gate.

Sau khi hoàn tất:

```c
sem_post(sem_gate);
```

Theo dõi:

```text
active_clients++
active_clients--
```

và:

```text
max_active_clients
```

### Validation

Với:

```text
gate_limit = 3
```

phải chứng minh:

```text
max_active_clients <= 3
```

---

# 13. Phase 10 — Logging

Mỗi transaction có thể tạo các event:

```text
ENTER_GATE
ACQUIRE_LOCK
BOOK_SUCCESS
OUT_OF_STOCK
RELEASE_LOCK
EXIT_GATE
```

Mỗi log chứa:

```text
timestamp
pid
action
remaining_tickets
```

### Circular Buffer

Khi:

```text
log_head == LOG_BUFFER_SIZE
```

quay lại:

```text
log_head = 0
```

---

# 14. Phase 11 — Cleanup

Server cleanup:

```text
munmap()
close()
sem_close()
sem_unlink()
shm_unlink()
```

Client cleanup:

```text
munmap()
close()
sem_close()
```

Client **không tự ý `shm_unlink()`** nếu server đang sở hữu lifecycle của resource.

### Error cleanup

Nếu initialization thất bại giữa chừng:

```text
cleanup only resources successfully created
```

---

# 15. Phase 12 — JSON Snapshot

Server xuất:

```text
runtime/state.json
```

Ví dụ:

```json
{
  "is_active": true,
  "sync_enabled": true,
  "total_capacity": 5,
  "tickets_left": 2,
  "successful_orders": 3,
  "failed_orders": 0,
  "active_clients": 2,
  "max_active_clients": 3,
  "total_requests": 30
}
```

Có thể chứa thêm logs.

---

# 16. Phase 13 — Dashboard

Chỉ triển khai sau khi CORE đã ổn định.

### UI components

- [ ] Inventory progress.
- [ ] Ticket counter.
- [ ] Gate occupancy.
- [ ] Max concurrency.
- [ ] Process pool.
- [ ] Audit log.
- [ ] Sync status.
- [ ] Server status.

### Status colors

```text
GRAY   = waiting
AMBER  = gate
PURPLE = critical section
GREEN  = success
RED    = failed
```

---

# 17. Phase 14 — Demo Scripts

## `run_sync_demo.sh`

```text
cleanup old resources
        ↓
start server -t 5 -g 3 -s 1
        ↓
run client -n 30
        ↓
capture result
        ↓
stop server
        ↓
verify cleanup
```

## `run_unsync_demo.sh`

```text
cleanup old resources
        ↓
start server -t 5 -g 3 -s 0
        ↓
run client -n 30
        ↓
capture result
        ↓
stop server
        ↓
verify cleanup
```

---

# 18. Phase 15 — Testing

Theo `TESTING_AND_DEMO.md`.

Phải kiểm tra:

- [ ] Build.
- [ ] Basic server.
- [ ] Basic client.
- [ ] Semaphore OFF.
- [ ] Semaphore ON.
- [ ] Gate limit.
- [ ] Inventory consistency.
- [ ] Circular log.
- [ ] Signal handling.
- [ ] Resource cleanup.
- [ ] Valgrind.

---

# 19. Phase 16 — Final Hardening

Trước khi nộp:

- [ ] `-Wall -Wextra -Wpedantic` không có warning nghiêm trọng.
- [ ] Không có zombie process.
- [ ] Không để lại `/dev/shm` resources.
- [ ] Không có semaphore name stale.
- [ ] Server không crash khi Ctrl+C.
- [ ] Client xử lý server chưa chạy.
- [ ] Client xử lý fork failure.
- [ ] Server xử lý resource initialization failure.
- [ ] Không dùng undefined behavior.
- [ ] README chạy được từ đầu đến cuối.

---

# 20. Thứ tự code khuyến nghị

Không code UI trước.

Thứ tự chính xác:

```text
1. common.h
       ↓
2. Makefile
       ↓
3. utils.c
       ↓
4. server.c — Shared Memory
       ↓
5. server.c — Semaphore
       ↓
6. server.c — Signal/Cleanup
       ↓
7. client.c — connect IPC
       ↓
8. client.c — fork
       ↓
9. client — sync=0
       ↓
10. client — Binary Semaphore
       ↓
11. client — Counting Semaphore
       ↓
12. Circular Log
       ↓
13. Testing
       ↓
14. JSON
       ↓
15. Dashboard
       ↓
16. README
```

---

# 21. Definition of Done

Một phase chỉ được đánh dấu hoàn thành khi:

```text
[x] Code
[x] Build
[x] Basic runtime test
[x] Error handling
[x] Cleanup
[x] Documentation
```

Không chuyển sang phase tiếp theo chỉ vì code "có vẻ chạy".

---

# 22. Final Priority

Nếu thời gian bị giới hạn:

### Priority A — bắt buộc

```text
Shared Memory
Semaphore
Multi-process
Critical Section
Race Condition
Semaphore ON/OFF
Counting Semaphore
Binary Semaphore
Cleanup
```

### Priority B

```text
Logging
JSON
Testing scripts
Valgrind
```

### Priority C

```text
Dashboard
Animation
Visual effects
```

**Không được hy sinh Priority A để làm Priority C.**
