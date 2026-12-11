# TESTING_AND_DEMO.md

# SyncGate — Testing & Demo Plan

## 1. Mục tiêu kiểm thử

File này định nghĩa cách chứng minh project đáp ứng:

> **Implement and Demo for Semaphores in IPC**

Mục tiêu chính:

1. Chứng minh Shared Memory hoạt động giữa các process.
2. Chứng minh Binary Semaphore bảo vệ Critical Section.
3. Chứng minh Counting Semaphore giới hạn concurrency.
4. Chứng minh Race Condition khi không synchronization.
5. Chứng minh Data Consistency khi bật Semaphore.
6. Chứng minh cleanup tài nguyên IPC.
7. Chuẩn bị kịch bản demo trước hội đồng.

---

# 2. Test Environment

## Standard configuration

```text
Operating System : Ubuntu 20.04 / 22.04 LTS / WSL2
Initial Tickets  : 5
Client Processes : 30
Gate Limit       : 3
```

Build:

```bash
make clean
make
```

Expected:

```text
bin/server
bin/client
```

---

# 3. Pre-Test Cleanup

Trước khi test, đảm bảo không có instance cũ.

Kiểm tra:

```bash
ps aux | grep server
ps aux | grep client
```

Kiểm tra Shared Memory:

```bash
ls -la /dev/shm
```

Nếu project có script cleanup riêng, sử dụng script đó.

Không xóa tài nguyên của chương trình khác trên máy.

---

# 4. TEST 01 — Server Startup

## Command

```bash
./bin/server -t 5 -g 3 -s 1
```

## Expected

Server phải:

```text
Create Shared Memory
Create Gate Semaphore
Create Mutex Semaphore
Initialize SystemState
Enter RUNNING state
```

Có thể kiểm tra:

```bash
ls -la /dev/shm
```

và process:

```bash
ps aux | grep bin/server
```

---

# 5. TEST 02 — Client Connection

Trong terminal khác:

```bash
./bin/client -n 1
```

Expected:

```text
Client opens existing Shared Memory
Client opens existing Semaphores
Client creates one child process
Child performs one transaction
Parent waits for child
```

Không được tạo Shared Memory mới từ client.

---

# 6. TEST 03 — Multi-Process

Command:

```bash
./bin/server -t 5 -g 3 -s 1
./bin/client -n 30
```

Expected:

```text
30 client processes created
```

Parent client phải `waitpid()` cho children.

Không có zombie process sau khi client kết thúc.

---

# 7. TEST 04 — Semaphore OFF / Race Condition

## Setup

```bash
./bin/server -t 5 -g 3 -s 0
```

Terminal khác:

```bash
./bin/client -n 30
```

## Expected purpose

Không sử dụng Semaphore để bảo vệ inventory.

Có thể sử dụng một delay rất ngắn trong đoạn test:

```text
READ
 ↓
short delay
 ↓
CHECK
 ↓
WRITE
```

Mục đích là tăng xác suất quan sát Race Condition.

## Quan sát

Có thể xuất hiện:

```text
successful_orders > 5
```

hoặc trạng thái inventory không nhất quán.

Kết quả không đảm bảo giống nhau ở mọi lần chạy.

### Quan trọng

Không được ghi trong báo cáo rằng:

```text
sync=0 ALWAYS produces 12–18 successful orders
```

Thay vào đó:

> "The unsynchronized workload intentionally creates a race window. The observed result depends on process scheduling and timing."

---

# 8. TEST 05 — Semaphore ON / Correctness

## Setup

```bash
./bin/server -t 5 -g 3 -s 1
```

Sau đó:

```bash
./bin/client -n 30
```

## Expected

```text
successful_orders = 5
tickets_left = 0
failed_orders = 25
```

Nếu transaction model là một request = một ticket purchase.

Các điều kiện invariant:

```text
successful_orders <= total_capacity
tickets_left >= 0
successful_orders + tickets_left = total_capacity
```

---

# 9. TEST 06 — Binary Semaphore

Mục tiêu:

> Chứng minh Mutex Semaphore bảo vệ Critical Section.

Trong Critical Section:

```text
sem_wait(mutex)
       ↓
read inventory
       ↓
check
       ↓
update
       ↓
write log
       ↓
sem_post(mutex)
```

## Evidence

Audit log không được có hai process cùng sửa inventory trong cùng một Critical Section.

Có thể ghi event:

```text
ACQUIRE_LOCK
BOOK_SUCCESS
RELEASE_LOCK
```

Ví dụ:

```text
12:01:10.100001 PID=1201 ACQUIRE_LOCK
12:01:10.100512 PID=1201 BOOK_SUCCESS remaining=4
12:01:10.100700 PID=1201 RELEASE_LOCK

12:01:10.100800 PID=1204 ACQUIRE_LOCK
...
```

---

# 10. TEST 07 — Counting Semaphore

Mục tiêu:

> Chứng minh Gate chỉ cho phép tối đa 3 process cùng lúc.

Configuration:

```text
gate_limit = 3
```

Theo dõi:

```text
active_clients
max_active_clients
```

## Expected

```text
max_active_clients <= 3
```

Ví dụ Dashboard:

```text
GATE

ACTIVE
██████████ 3 / 3

MAX CONCURRENCY
3
```

Nếu có lúc:

```text
active_clients = 4
```

thì Counting Semaphore implementation đang sai hoặc counter được cập nhật sai vị trí.

---

# 11. TEST 08 — Semaphore Comparison Matrix

| Metric | `sync=0` | `sync=1` |
|---|---|---|
| Tickets | 5 | 5 |
| Clients | 30 | 30 |
| Gate limit | 3 | 3 |
| Inventory protected | No | Yes |
| Binary Semaphore | Disabled | Enabled |
| Counting Semaphore | Disabled/unused according to test design | Enabled |
| Race Condition | Possible / intentionally induced | Prevented |
| Successful orders | May exceed 5 in race demonstration | Exactly ≤ 5 |
| Final tickets | May be inconsistent | Exactly 0 if 5 successful |
| Max gate concurrency | Not guaranteed if gate is disabled | ≤ 3 |
| Log consistency | May be inconsistent if unprotected | Protected |

> Với `sync=0`, project phải ghi rõ Semaphore nào được tắt. Nếu muốn đối chứng riêng Binary Semaphore, có thể bổ sung test matrix riêng thay vì tắt cả hai cơ chế.

---

# 12. TEST 09 — Shared Memory Verification

Trong khi server đang chạy:

```bash
ls -la /dev/shm
```

Có thể thấy các POSIX Shared Memory / semaphore-related objects tùy cách Linux expose chúng.

Điều cần chứng minh:

```text
server
  ↓
creates IPC resource
  ↓
client
  ↓
accesses same state
```

Client không được dùng file riêng để thay thế Shared Memory.

---

# 13. TEST 10 — Signal Handling

Start:

```bash
./bin/server -t 5 -g 3 -s 1
```

Nhấn:

```text
Ctrl+C
```

Expected:

```text
SIGINT received
        ↓
shutdown flag
        ↓
stop main loop
        ↓
cleanup
        ↓
exit
```

Test thêm:

```bash
kill -TERM <server_pid>
```

Expected tương tự.

---

# 14. TEST 11 — Resource Cleanup

Sau khi server dừng:

```bash
ls -la /dev/shm
```

Không được còn resource do project tạo.

Có thể kiểm tra thêm process:

```bash
ps aux | grep flashsale
```

Expected:

```text
No orphan server
No client zombie
No stale project IPC resource
```

---

# 15. TEST 12 — Server Not Running

Không chạy server.

Sau đó:

```bash
./bin/client -n 30
```

Expected:

```text
shm_open failed
```

Client phải:

- In lỗi rõ ràng.
- Không crash.
- Không tạo resource.
- Exit với status khác 0.

---

# 16. TEST 13 — Invalid Arguments

Ví dụ:

```bash
./bin/server -t -1 -g 3 -s 1
```

hoặc:

```bash
./bin/server -t 5 -g 0 -s 1
```

Expected:

```text
Invalid configuration
Usage information
```

Không tạo IPC resource nếu configuration không hợp lệ.

---

# 17. TEST 14 — Fork Failure Handling

Nếu `fork()` thất bại:

- Client phải phát hiện lỗi.
- Không crash toàn bộ không kiểm soát.
- Cleanup resources của chính client.
- Parent phải xử lý children đã tạo.

---

# 18. TEST 15 — Valgrind

Có thể chạy server/client dưới Valgrind trong các test phù hợp.

Ví dụ:

```bash
valgrind --leak-check=full ./bin/client -n 1
```

Kiểm tra:

```text
definitely lost
indirectly lost
possibly lost
```

Mục tiêu:

```text
definitely lost: 0 bytes
```

> POSIX IPC resources như Named Semaphore và Shared Memory không được đánh giá chỉ bằng Valgrind. Phải kết hợp kiểm tra `sem_unlink()` / `shm_unlink()` và `/dev/shm`.

---

# 19. TEST 16 — Circular Buffer

Giả sử:

```text
LOG_BUFFER_SIZE = 100
```

Tạo nhiều hơn 100 event.

Expected:

```text
log_head
    ↓
0 → 1 → ... → 99 → 0 → 1 ...
```

Chỉ giữ lại `LOG_BUFFER_SIZE` event gần nhất.

Không được ghi ra ngoài giới hạn mảng.

---

# 20. TEST 17 — JSON Snapshot

Server phải tạo/cập nhật snapshot.

Ví dụ:

```json
{
  "is_active": true,
  "sync_enabled": true,
  "total_capacity": 5,
  "tickets_left": 2,
  "successful_orders": 3,
  "failed_orders": 0,
  "active_clients": 1,
  "max_active_clients": 3,
  "total_requests": 30
}
```

Dashboard đọc dữ liệu này.

---

# 21. FINAL DEMO SCRIPT

Đây là trình tự nên dùng khi bảo vệ.

## Step 1 — Build

```bash
make clean
make
```

Nói:

> "The project is implemented as two independent binaries: server and client."

---

## Step 2 — Start synchronized server

```bash
./bin/server -t 5 -g 3 -s 1
```

Giải thích:

```text
5 tickets
3 concurrent gate slots
Semaphore enabled
```

---

## Step 3 — Run 30 clients

```bash
./bin/client -n 30
```

Quan sát Dashboard.

---

## Step 4 — Show result

Expected:

```text
Total tickets     = 5
Successful orders = 5
Remaining tickets = 0
Failed orders     = 25
Max gate          <= 3
```

---

## Step 5 — Explain Counting Semaphore

Nói:

> "The counting semaphore has an initial value of 3, so at most three client processes can enter the service gate simultaneously."

---

## Step 6 — Explain Binary Semaphore

Nói:

> "The binary semaphore protects the critical section where inventory and transaction logs are modified."

---

## Step 7 — Race Condition Demo

Restart:

```bash
./bin/server -t 5 -g 3 -s 0
./bin/client -n 30
```

Quan sát sự khác biệt.

Nói:

> "When synchronization is disabled, concurrent processes can read and update the same inventory without mutual exclusion. This creates a race condition."

---

## Step 8 — Cleanup

Nhấn:

```text
Ctrl+C
```

Sau đó:

```bash
ls -la /dev/shm
```

Nói:

> "The server owns the lifecycle of the IPC resources and removes them during shutdown."

---

# 22. Hội đồng có thể hỏi gì?

## Q1. Semaphore dùng để làm gì?

Trả lời:

> Semaphore là cơ chế đồng bộ hóa cho phép kiểm soát quyền truy cập tài nguyên dùng chung giữa các process.

## Q2. Tại sao cần Binary Semaphore?

> Để đảm bảo Mutual Exclusion, chỉ một process được sửa inventory và log trong Critical Section tại một thời điểm.

## Q3. Counting Semaphore khác gì Binary Semaphore?

> Counting Semaphore có thể có nhiều permit và dùng để giới hạn concurrency. Binary Semaphore chỉ có trạng thái khóa/mở và dùng để bảo vệ Critical Section.

## Q4. Shared Memory có phải Semaphore không?

> Không. Shared Memory là kênh IPC để chia sẻ dữ liệu; Semaphore là cơ chế synchronization bảo vệ việc truy cập dữ liệu đó.

## Q5. Vì sao `tickets_left--` có Race Condition?

> Vì thao tác logic gồm đọc, tính toán và ghi. Nhiều process có thể đọc cùng một giá trị trước khi process khác ghi kết quả.

## Q6. `shm_open()` làm gì?

> Tạo hoặc mở một POSIX Shared Memory object có tên.

## Q7. Vì sao cần `ftruncate()`?

> Để thiết lập kích thước của Shared Memory object trước khi sử dụng.

## Q8. `mmap()` làm gì?

> Ánh xạ Shared Memory vào không gian địa chỉ của process để chương trình truy cập vùng dữ liệu dùng chung qua con trỏ.

## Q9. Vì sao client không `shm_unlink()`?

> Server là owner của resource lifecycle. Client chỉ mở và đóng resource; server chịu trách nhiệm unlink resource.

## Q10. Tại sao cần signal handling?

> Để khi Ctrl+C hoặc SIGTERM, server có thể thoát có kiểm soát và giải phóng IPC resources.

---

# 23. Final Acceptance Criteria

Project đạt yêu cầu khi:

```text
[x] Server binary
[x] Client binary
[x] POSIX Shared Memory
[x] Binary Semaphore
[x] Counting Semaphore
[x] Multi-process
[x] Critical Section
[x] Race Condition demonstration
[x] Semaphore ON/OFF comparison
[x] Gate concurrency measurement
[x] Circular Log
[x] Signal handling
[x] Resource cleanup
[x] Build system
[x] Demo scripts
[x] Documentation
```

### Core requirement

```text
IMPLEMENT
    ↓
Semaphore
    ↓
IPC
    ↓
MULTI-PROCESS SYNCHRONIZATION
    ↓
DEMO
    ↓
ON vs OFF
```

Đây là tiêu chí quan trọng nhất của project.
