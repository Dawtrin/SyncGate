# CƠ SỞ LÝ THUYẾT CHUẨN GIÁO TRÌNH, BẢN CHẤT HỆ ĐIỀU HÀNH & CẨM NANG VẤN ĐÁP
**Đề tài:** *Implement and Demo for Semaphores in IPC (SyncGate — POSIX IPC Concurrent Ticket Booking System)*  
**Dành cho:** **Trần Viết Đạt (Thành viên 2)** — *Dùng cho cả 2 mục đích: (1) Đưa vào Chương Cơ sở Lý thuyết của Báo cáo Word / Slide thuyết trình, và (2) Hiểu sâu bản chất gốc rễ để trả lời vấn đáp điểm 10.*

---

## MỤC LỤC
- **[PHẦN I: CƠ SỞ LÝ THUYẾT CHUẨN GIÁO TRÌNH (DÙNG CHO BÁO CÁO & SLIDE)](#phần-i-cơ-sở-lý-thuyết-chuẩn-giáo-trình-dùng-cho-báo-cáo--slide)**
  1. [Giao tiếp liên tiến trình (IPC) & Bài toán Vùng Găng (Critical Section Problem)](#1-giao-tiếp-liên-tiến-trình-ipc--bài-toán-vùng-găng-critical-section-problem)
  2. [Lý thuyết Semaphore của E. W. Dijkstra (1965)](#2-lý-thuyết-semaphore-của-e-w-dijkstra-1965)
  3. [Đặc tả Bộ hàm Chuẩn POSIX Semaphore & Shared Memory trên Linux](#3-đặc-tả-bộ-hàm-chuẩn-posix-semaphore--shared-memory-trên-linux)
  4. [Hai Bài toán Đồng bộ Kinh điển Ứng dụng Semaphore (Trọng tâm Thành viên 2)](#4-hai-bài-toán-đồng-bộ-kinh-điển-ứng-dụng-semaphore-trọng-tâm-thành-viên-2)
- **[PHẦN II: BẢN CHẤT KỸ THUẬT CHUYÊN SÂU GẮN VỚI CODE C (ĐỂ HIỂU GỐC RỄ & CHỈ CODE)](#phần-ii-bản-chất-kỹ-thuật-chuyên-sâu-gắn-với-code-c-để-hiểu-gốc-rễ--chỉ-code)**
  5. [Bản chất POSIX Semaphore ở tầng Nhân Linux (`futex` & Kernel Wait Queue)](#5-bản-chất-posix-semaphore-ở-tầng-nhân-linux-futex--kernel-wait-queue)
  6. [Giải phẫu Code Thuật toán First Readers-Writers trong `src/client.c`](#6-giải-phẫu-code-thuật-toán-first-readers-writers-trong-srcclientc)
  7. [Giải phẫu Code Chống Deadlock `safe_sem_timedwait()`, `EINTR` & Permit Rollback](#7-giải-phẫu-code-chống-deadlock-safe_sem_timedwait-eintr--permit-rollback)
  8. [Giải phẫu Chỉ thị Nguyên tử Phần cứng CPU (Atomic Fetch-And-Add & CAS)](#8-giải-phẫu-chỉ-thị-nguyên-tử-phần-cứng-cpu-atomic-fetch-and-add--cas)
  9. [Bản chất 7 Bất biến Toán học (Formal Concurrency Invariants)](#9-bản-chất-7-bất-biến-toán-học-formal-concurrency-invariants)
- **[PHẦN III: BỘ 12 CÂU HỎI VẤN ĐÁP XOÁY CỦA GIẢNG VIÊN & CÂU TRẢ LỜI MẪU ĐIỂM 10](#phần-iii-bộ-12-câu-hỏi-vấn-đáp-xoáy-của-giảng-viên--câu-trả-lời-mẫu-điểm-10)**

---

# PHẦN I: CƠ SỞ LÝ THUYẾT CHUẨN GIÁO TRÌNH (DÙNG CHO BÁO CÁO & SLIDE)

## 1. GIAO TIẾP LIÊN TIẾN TRÌNH (IPC) & BÀI TOÁN VÙNG GĂNG (CRITICAL SECTION PROBLEM)

### 1.1. Không gian địa chỉ độc lập và nhu cầu IPC qua Shared Memory
Trong Hệ điều hành UNIX/Linux, mỗi tiến trình (Process) được tạo ra bằng lời gọi hệ thống `fork()` sở hữu một **Không gian địa chỉ ảo độc lập (Isolated Virtual Address Space)**. Khi tiến trình con sửa đổi một biến toàn cục, cơ chế *Copy-on-Write (CoW)* của nhân Linux sẽ tạo ra một bản sao trang nhớ riêng, khiến các tiến trình khác không thấy được sự thay đổi đó.

Để nhiều tiến trình độc lập cùng truy cập và cập nhật chung một kho dữ liệu (như kho vé `SystemState` trong dự án SyncGate), Hệ điều hành cung cấp cơ chế **POSIX Shared Memory (Bộ nhớ chia sẻ)**:
- Một vùng nhớ vật lý trong RAM (`/dev/shm/shm_ticket_service`) được ánh xạ trực tiếp vào không gian địa chỉ ảo của tất cả các tiến trình thông qua hệ thống bảng trang (Page Table) bằng hàm `mmap(..., MAP_SHARED, ...)`.
- Đây là cơ chế IPC có **tốc độ nhanh nhất** trong Hệ điều hành vì dữ liệu được đọc/ghi trực tiếp trên RAM ở tốc độ phần cứng mà không cần sao chép qua nhân (Zero-copy between Kernel and User space sau khi map).

### 1.2. Hiện tượng Race Condition và lỗi TOCTOU
Khi nhiều tiến trình đồng thời đọc và ghi vào cùng một vùng nhớ chia sẻ mà không có cơ chế điều phối, kết quả cuối cùng phụ thuộc vào thứ tự lập lịch ngẫu nhiên của CPU (**Race Condition**).

**Ví dụ minh họa lỗi TOCTOU (*Time-Of-Check to Time-Of-Use*) khi còn đúng 1 vé cuối cùng (`tickets_left = 1`):**

| Thời điểm | Tiến trình $P_1$ (CPU Core 1) | Tiến trình $P_2$ (CPU Core 2) | Giá trị `tickets_left` trong RAM |
| :---: | :--- | :--- | :---: |
| $t_1$ | Đọc `snapshot = tickets_left` (thấy `1 > 0`) | — | `1` |
| $t_2$ | *(Bị ngắt ngữ cảnh / Context Switch)* | Đọc `snapshot = tickets_left` (cũng thấy `1 > 0`!) | `1` |
| $t_3$ | Ghi `tickets_left--` (Bán vé thành công) | — | `0` |
| $t_4$ | — | Ghi `tickets_left--` (Cũng bán vé thành công!) | **`-1` (Bán lố / Over-sold!)** |

### 1.3. Cấu trúc Vùng Găng và 3 Điều kiện Chuẩn của Lời giải Đồng bộ
Đoạn mã truy cập tài nguyên dùng chung được gọi là **Vùng Găng (Critical Section)**. Cấu trúc chuẩn của một tiến trình đồng thời gồm 4 phần:

```text
┌───────────────────────────────────────────────────────────┐
│  1. ENTRY SECTION (Vùng vào): Xin phép vào Vùng Găng      │  <-- sem_timedwait()
├───────────────────────────────────────────────────────────┤
│  2. CRITICAL SECTION (Vùng găng): Đọc/Sửa/Ghi kho vé      │  <-- Chỉ 1 Writer được ở đây
├───────────────────────────────────────────────────────────┤
│  3. EXIT SECTION (Vùng ra): Giải phóng quyền truy cập     │  <-- sem_post()
├───────────────────────────────────────────────────────────┤
│  4. REMAINDER SECTION (Vùng còn lại): Xử lý cục bộ, thoát │
└───────────────────────────────────────────────────────────┘
```

Theo giáo trình *Operating System Concepts (Silberschatz, Galvin, Gagne)*, mọi giải pháp giải quyết bài toán Vùng Găng phải thỏa mãn đồng thời **3 điều kiện bắt buộc**:
1. **Mutual Exclusion (Loại trừ tương hỗ)**: Nếu tiến trình $P_i$ đang thực thi trong Vùng Găng của nó, thì không một tiến trình nào khác có quyền sửa đổi dữ liệu được phép ở trong Vùng Găng cùng lúc.
2. **Progress (Tiến triển)**: Nếu không có tiến trình nào đang ở trong Vùng Găng và có các tiến trình muốn vào, thì việc chọn ai được vào tiếp theo không được phép trì hoãn vô hạn.
3. **Bounded Waiting (Chờ có giới hạn)**: Phải tồn tại một giới hạn về số lần các tiến trình khác được phép vào Vùng Găng sau khi một tiến trình đã gửi yêu cầu xin vào (chống hiện tượng đói tài nguyên — *Starvation*).

---

## 2. LÝ THUYẾT SEMAPHORE CỦA E. W. DIJKSTRA (1965)

### 2.1. Định nghĩa Toán học và Cấu trúc Semaphore trong Hệ điều hành
Năm 1965, nhà khoa học máy tính **Edsger W. Dijkstra** giới thiệu khái niệm **Semaphore**. Trong nhân Hệ điều hành, một Semaphore $S$ là một cấu trúc dữ liệu gồm 2 thành phần:
```c
struct KernelSemaphore {
    int value;              // Biến nguyên không âm đại diện cho số lượng permit khả dụng
    WaitQueue waiting_list; // Hàng đợi FIFO chứa PCB của các tiến trình đang ngủ chờ
};
```
Semaphore $S$ chỉ được phép truy cập thông qua **2 thao tác nguyên tử (Atomic Operations)** không thể bị chia cắt là **$P(S)$** (từ tiếng Hà Lan *Proberen* — kiểm tra, tương ứng `sem_wait`) và **$V(S)$** (*Verhogen* — tăng lên, tương ứng `sem_post`):

```text
// Thao tác P(S) — sem_wait(S)                // Thao tác V(S) — sem_post(S)
atomic void P(Semaphore *S) {                 atomic void V(Semaphore *S) {
    S->value = S->value - 1;                      S->value = S->value + 1;
    if (S->value < 0) {                           if (S->value <= 0) {
        add_to_queue(S->waiting_list, my_PCB);        PCB *P = remove_from_queue(S->waiting_list);
        block_current_process(); // SLEEPING          wakeup_process(P); // SLEEPING -> READY
    }                                             }
}                                             }
```
> *(Lưu ý quy ước hiển thị POSIX: Trong chuẩn POSIX, giá trị `S->value` luôn được giữ $\ge 0$; khi `S->value == 0`, tiến trình gọi `sem_wait` sẽ ngủ trên `waiting_list` cho tới khi có tiến trình khác gọi `sem_post`)*.

### 2.2. Phân loại Semaphore và Ứng dụng trong SyncGate

| Tiêu chí so sánh | **Binary Semaphore (Khóa nhị phân / Mutex)** | **Counting Semaphore (Khóa đếm)** |
| :--- | :--- | :--- |
| **Miền giá trị** | Chỉ nhận giá trị **`0`** (Đã khóa) hoặc **`1`** (Đang mở). | Nhận giá trị nguyên không âm từ **`0` đến `K`** ($K > 1$). |
| **Giá trị khởi tạo** | Khởi tạo bằng **`1`**. | Khởi tạo bằng **`K`** (số lượng bản sao tài nguyên / số slot cho phép). |
| **Mục đích sử dụng** | **Bảo vệ Vùng Găng (Mutual Exclusion)**: Đảm bảo chỉ duy nhất 1 tiến trình được truy cập tài nguyên tại 1 thời điểm. | **Điều tiết tải / Quản lý Pool tài nguyên (Rate Limiting)**: Cho phép tối đa $K$ tiến trình cùng hoạt động song song. |
| **Áp dụng trong dự án SyncGate** | 1. `/sem_ticket_mutex` (Bảo vệ kho vé & mảng ghế)<br>2. `/sem_ticket_rmutex` (Bảo vệ biến đếm `readers_count`)<br>3. `/sem_ticket_log` (Bảo vệ bộ đệm `logs[300]`) | `/sem_ticket_gate` (Khởi tạo $= 3$ hoặc $5$: Cổng giới hạn lưu lượng khách được bước vào sảnh chờ cùng lúc). |

---

## 3. ĐẶC TẢ BỘ HÀM CHUẨN POSIX SEMAPHORE & SHARED MEMORY TRÊN LINUX

### 3.1. Phân biệt POSIX Named Semaphore và Unnamed Semaphore
Chuẩn POSIX (`<semaphore.h>`) cung cấp 2 loại Semaphore:
1. **Named Semaphore (Semaphore định danh — Sử dụng trong SyncGate)**:
   - Có tên định danh dạng đường dẫn bắt đầu bằng dấu `/` (ví dụ: `"/sem_ticket_mutex"`).
   - Được nhân Linux tạo thành file thực tế trong RAM tại `/dev/shm/sem.sem_ticket_mutex`.
   - Khởi tạo/mở bằng `sem_open()`. Rất lý tưởng cho các tiến trình độc lập hoàn toàn (`bin/server` và `bin/client`) kết nối qua tên.
2. **Unnamed Semaphore (Semaphore vô danh / Memory-based)**:
   - Không có tên file, biến `sem_t` phải được đặt trực tiếp bên trong vùng Shared Memory và khởi tạo bằng `sem_init(&sem, pshared=1, value)`.

### 3.2. Bảng Đặc tả API Chuẩn POSIX Sử dụng trong Đồ án
*(Bảng này có thể copy trực tiếp vào Báo cáo Word)*

| Tên hàm POSIX | Thư viện & Chữ ký hàm (Prototype) | Chức năng & Cơ chế hoạt động |
| :--- | :--- | :--- |
| **`shm_open()`** | `<sys/mman.h>`<br>`int shm_open(const char *name, int oflag, mode_t mode);` | Tạo mới (`O_CREAT \| O_EXCL \| O_RDWR`) hoặc mở đối tượng Shared Memory trong `/dev/shm`, trả về File Descriptor (`fd`). |
| **`ftruncate()`** | `<unistd.h>`<br>`int ftruncate(int fd, off_t length);` | Cấp phát kích thước thực tế cho vùng nhớ chia sẻ đúng bằng `sizeof(SystemState)` bytes. |
| **`mmap()`** | `<sys/mman.h>`<br>`void *mmap(void *addr, size_t len, int prot, int flags, int fd, off_t offset);` | Ánh xạ đối tượng Shared Memory vào không gian địa chỉ ảo của tiến trình với cờ `MAP_SHARED` để chia sẻ tức thời. |
| **`sem_open()`** | `<semaphore.h>`<br>`sem_t *sem_open(const char *name, int oflag, mode_t mode, unsigned int value);` | Tạo mới (ở Server với giá trị khởi tạo `value`) hoặc mở (ở Client với `oflag = 0`) một POSIX Named Semaphore. |
| **`sem_wait()`** | `<semaphore.h>`<br>`int sem_wait(sem_t *sem);` | Thao tác $P(S)$: Giảm semaphore đi 1. Nếu giá trị đang bằng 0, tiến trình bị chặn (ngủ) vô thời hạn cho đến khi $> 0$. |
| **`sem_timedwait()`** | `<semaphore.h>`<br>`int sem_timedwait(sem_t *sem, const struct timespec *abs_timeout);` | **Thao tác $P(S)$ có thời hạn**: Giống `sem_wait`, nhưng nếu đến mốc thời gian tuyệt đối `abs_timeout` vẫn chưa lấy được khóa thì thoát ngay với `errno = ETIMEDOUT`. |
| **`sem_post()`** | `<semaphore.h>`<br>`int sem_post(sem_t *sem);` | Thao tác $V(S)$: Tăng semaphore lên 1 và đánh thức 1 tiến trình đang chờ trong hàng đợi của nhân Linux. |
| **`sem_close()`** | `<semaphore.h>`<br>`int sem_close(sem_t *sem);` | Đóng kết nối của tiến trình hiện tại tới Semaphore (không xóa Semaphore khỏi hệ thống). |
| **`sem_unlink()`** | `<semaphore.h>`<br>`int sem_unlink(const char *name);` | Xóa tên Semaphore khỏi `/dev/shm` (chỉ được gọi bởi Server Daemon khi tắt hệ thống). |

---

## 4. HAI BÀI TOÁN ĐỒNG BỘ KINH ĐIỂN ỨNG DỤNG SEMAPHORE (TRỌNG TÂM THÀNH VIÊN 2)

### 4.1. Bài toán First Readers-Writers (Courtois et al., 1971)

#### A. Phát biểu bài toán
Một cơ sở dữ liệu (kho vé `SystemState`) được chia sẻ giữa hai loại tiến trình:
- **Readers (Tiến trình đọc)**: Chỉ đọc thông tin tồn kho, không làm biến đổi dữ liệu.
- **Writers (Tiến trình ghi)**: Cập nhật, đặt ghế và trừ số lượng vé tồn kho.

**Yêu cầu đồng bộ**:
1. Nhiều Readers được phép đọc kho vé **song song cùng một lúc** (Parallel Reading).
2. Một Writer khi đang ghi phải có **quyền độc quyền tuyệt đối** (không có bất kỳ Writer nào khác và không có bất kỳ Reader nào ở trong Vùng Găng cùng lúc).

#### B. Cấu trúc dữ liệu & Semaphore sử dụng
- `sem_mutex` (Binary Semaphore, khởi tạo $= 1$): Bảo vệ quyền truy cập kho vé chung giữa tập Readers và từng Writer.
- `sem_rmutex` (Binary Semaphore, khởi tạo $= 1$): Bảo vệ biến đếm `readers_count` khi các Readers cùng vào/ra.
- `int readers_count` (Biến nguyên trong Shared Memory, khởi tạo $= 0$): Đếm số lượng Readers đang hoạt động cùng lúc.

#### C. Lưu đồ Giải thuật Song song (Đưa lên Slide rất đẹp)

```text
         LUỒNG TIẾN TRÌNH READER                              LUỒNG TIẾN TRÌNH WRITER
┌─────────────────────────────────────────┐          ┌─────────────────────────────────────────┐
│ 1. P(sem_gate)       // Vào cổng        │          │ 1. P(sem_gate)       // Vào cổng        │
│ 2. P(sem_rmutex)     // Khóa biến đếm   │          │ 2. P(sem_mutex)      // Khóa độc quyền  │
│    readers_count++                      │          │                                         │
│    if (readers_count == 1)              │          │    ┌───────────────────────────────┐    │
│        P(sem_mutex)  // Chặn Writers!   │◄─Khóa chéo─►  │ VÙNG GĂNG GHI (ĐỘC QUYỀN 100%)│    │
│ 3. V(sem_rmutex)     // Mở cho Reader #2│          │    │  • Kiểm tra: readers_count==0 │    │
│                                         │          │    │  • Cấp phát ghế First-Fit     │    │
│    ┌───────────────────────────────┐    │          │    │  • Trừ vé: tickets_left--     │    │
│    │ VÙNG ĐỌC SONG SONG (N READERS)│    │          │    └───────────────────────────────┘    │
│    │  • Đọc snapshot = tickets_left│    │          │                                         │
│    └───────────────────────────────┘    │          │ 3. V(sem_mutex)      // Nhả khóa kho vé │
│                                         │          │ 4. V(sem_gate)       // Rời cổng        │
│ 4. P(sem_rmutex)     // Khóa biến đếm   │          └─────────────────────────────────────────┘
│    readers_count--                      │
│    if (readers_count == 0)              │
│        V(sem_mutex)  // Mở cho Writers! │
│ 5. V(sem_rmutex)                        │
│ 6. V(sem_gate)       // Rời cổng        │
└─────────────────────────────────────────┘
```

---

### 4.2. Bài toán Deadlock & Starvation (4 Điều kiện Coffman, 1971)

#### A. 4 Điều kiện Cần và Đủ để xảy ra Deadlock (Coffman Conditions)
Một hệ thống đa tiến trình rơi vào trạng thái **Deadlock (Khóa chết)** khi và chỉ khi thỏa mãn đồng thời cả 4 điều kiện sau:
1. **Mutual Exclusion (Loại trừ tương hỗ)**: Tài nguyên tại một thời điểm chỉ do 1 tiến trình nắm giữ.
2. **Hold and Wait (Giữ và Chờ)**: Tiến trình đang nắm giữ ít nhất 1 tài nguyên (ví dụ đã lấy `sem_gate`) và đồng thời đứng chờ vô hạn để xin thêm tài nguyên khác (`sem_mutex`) đang bị tiến trình khác giữ.
3. **No Preemption (Không trưng dụng)**: Tài nguyên không thể bị tước đoạt cưỡng bức từ tay tiến trình đang giữ nó.
4. **Circular Wait (Chờ vòng tròn)**: Tồn tại một chu trình khép kín các tiến trình chờ khóa của nhau ($P_1$ chờ khóa của $P_2$, $P_2$ chờ khóa của $P_1$).

#### B. Chiến lược Phá vỡ Deadlock trong SyncGate của Thành viên 2
Để ngăn chặn tuyệt đối Deadlock, hệ thống SyncGate áp dụng **2 kỹ thuật cấp Hệ điều hành**:
1. **Phá vỡ điều kiện *Circular Wait* bằng Phân cấp thứ tự khóa nghiêm ngặt (Strict Lock Ordering)**:
   - Mọi tiến trình bắt buộc phải xin khóa theo đúng thứ tự chiều thuận:
     $$\texttt{sem\_gate} \longrightarrow \texttt{sem\_rmutex} \longrightarrow \texttt{sem\_mutex} \longrightarrow \texttt{sem\_log}$$
   - Không bao giờ có tiến trình nào giữ khóa bậc sau mà quay ngược lại xin khóa bậc trước.
2. **Phá vỡ điều kiện *Hold and Wait / Indefinite Blocking* bằng `sem_timedwait()` kết hợp Rollback Permit**:
   - Không bao giờ dùng `sem_wait()` chờ vô thời hạn. Mọi thao tác xin khóa đều bị giới hạn bởi ngưỡng thời gian tuyệt đối `timeout_sec` qua `sem_timedwait()`.
   - Khi một tiến trình đang giữ `sem_gate` mà chờ `sem_mutex` quá hạn (`ETIMEDOUT`), nó **tự động từ bỏ việc chờ, trả lại permit `sem_gate` đã giữ (`sem_post(sem_gate)`)** và kết thúc giao dịch an toàn.

---
---

# PHẦN II: BẢN CHẤT KỸ THUẬT CHUYÊN SÂU GẮN VỚI CODE C (ĐỂ HIỂU GỐC RỄ & CHỈ CODE)

Phần này giúp bạn hiểu tường tận từng dòng lệnh C trong dự án hoạt động thế nào dưới nhân Linux để tự tin trả lời mọi câu hỏi vặn vẹo.

## 5. BẢN CHẤT POSIX SEMAPHORE Ở TẦNG NHÂN LINUX (`futex` & KERNEL WAIT QUEUE)

- Một biến `int S = 1` thông thường khi giảm `S--` bị dịch ra 3 lệnh máy Assembly (`MOV` $\rightarrow$ `SUB` $\rightarrow$ `MOV`). Nếu hệ điều hành chuyển ngữ cảnh (Context Switch) ngay giữa lệnh `MOV` và `SUB`, hai tiến trình sẽ cùng nhìn thấy giá trị cũ.
- Ngược lại, POSIX Semaphore (`sem_t`) trong thư viện `glibc` của Linux được cài đặt trên nền tảng **`futex` (Fast Userspace Mutex)**:
  - Khi gọi `sem_wait()` / `sem_timedwait()` mà khóa đang mở (`value > 0`): Tiến trình thực hiện lệnh nguyên tử phần cứng ở User-space để giảm giá trị mà không cần gọi vào Kernel (tốc độ nano-giây).
  - Khi khóa đã đóng (`value == 0`): Tiến trình gọi System Call `sys_futex(..., FUTEX_WAIT_BITSET, ...)` xuống nhân Linux. Nhân Linux đưa tiến trình vào trạng thái ngủ **`TASK_INTERRUPTIBLE`** trong **Kernel Wait Queue** của Semaphore.
  - **Lợi ích cốt lõi**: Tiến trình ngủ trong Kernel Wait Queue **chiếm 0% CPU**, nhường toàn bộ nhân CPU cho tiến trình đang ở trong Vùng Găng chạy nhanh nhất có thể!

---

## 6. GIẢI PHẪU CODE THUẬT TOÁN FIRST READERS-WRITERS TRONG `src/client.c`

Hãy mở `src/client.c` (dòng 92 – 195) và nắm rõ 3 điểm mấu chốt sau:

### 6.1. Tại sao nếu bỏ `sem_rmutex` thì hệ thống sẽ vỡ ngay lập tức?
Xem đoạn code khi Reader đi vào (`src/client.c` dòng 116 – 160):
```c
/* 2. Acquire Readers Mutex (protects readers_count) */
if (safe_sem_timedwait(sem_rmutex, timeout_sec) != 0) { ... }

state->readers_count++;
if (state->readers_count == 1) {
    if (safe_sem_timedwait(sem_mutex, timeout_sec) != 0) {
        /* Rollback nếu Reader đầu tiên bị timeout khi chờ Writer */
        state->readers_count--;
        safe_sem_post(sem_rmutex);
        ...
    }
}
safe_sem_post(sem_rmutex);
```
- **Giả sử không có `sem_rmutex`**:
  - Khi `readers_count` đang bằng `0`, hai tiến trình Reader $R_1$ và $R_2$ cùng chạy lệnh `state->readers_count++` trên 2 nhân CPU.
  - Do Race Condition trên chính biến `readers_count`, cả $R_1$ và $R_2$ có thể cùng nhìn thấy `readers_count == 1`!
  - Hậu quả: **Cả $R_1$ và $R_2$ đều chui vào nhánh `if` và cùng gọi `sem_timedwait(sem_mutex)`!** $R_1$ lấy được `sem_mutex`, còn $R_2$ bị chính đồng đội Reader của mình khóa chết ở cửa `sem_mutex`!
  - Hoặc nguy hiểm hơn: Khi $R_1$ và $R_2$ đọc xong và cùng giảm `state->readers_count--` mà không có `sem_rmutex`, biến `readers_count` bị mất lần trừ (Lost Update), giảm từ `2` xuống `1` thay vì về `0`. Vì không bao giờ về `0`, **không ai gọi `sem_post(sem_mutex)`**, khóa chết toàn bộ Writers vĩnh viễn!

### 6.2. Tại sao phải gọi `safe_sem_post(sem_rmutex)` ở dòng 160 TRƯỚC KHI đọc vé?
- Vì ngay bên dưới dòng 160 là Vùng Đọc (`int snapshot_stock = state->tickets_left;` và `usleep(2000)`).
- Khi Reader #1 nhả `sem_rmutex` ở dòng 160, các Reader #2, #3, #4 mới có thể đi qua dòng 116 để cùng nhảy vào Vùng Đọc song song với Reader #1!
- Nếu giữ `sem_rmutex` cho tới lúc đọc xong mới nhả thì tại một thời điểm chỉ có 1 Reader đọc được, biến thuật toán song song thành tuần tự.

---

## 7. GIẢI PHẪU CODE CHỐNG DEADLOCK `safe_sem_timedwait()`, `EINTR` & PERMIT ROLLBACK

### 7.1. Tại sao `sem_timedwait` bắt buộc phải tính thời gian tuyệt đối (`CLOCK_REALTIME`) trước vòng lặp `while`?
Xem hàm `safe_sem_timedwait` tại `include/common.h` (dòng 49 – 71):
```c
struct timespec ts;
clock_gettime(CLOCK_REALTIME, &ts);
ts.tv_sec += timeout_sec; // Ví dụ: Hiện tại là 12:00:00 -> Hạn chót cố định là 12:00:02

while (sem_timedwait(sem, &ts) == -1) {
    if (errno == EINTR) continue;   /* Bị Signal làm gián đoạn -> chờ tiếp tới đúng 12:00:02 */
    if (errno == ETIMEDOUT) return ETIMEDOUT;
    return -1;
}
```
- Nếu truyền thời gian tương đối (ví dụ "chờ 2 giây"): Khi tiến trình ngủ được `1.5 giây` thì nhận một tín hiệu của Hệ điều hành (`EINTR`), vòng lặp `while` gọi lại hàm sẽ đếm lại `2 giây` mới từ đầu (tổng cộng thành `3.5 giây`).
- Nhờ tính mốc tuyệt đối `ts` **một lần duy nhất bên ngoài vòng lặp `while`**, dù bị `EINTR` ngắt bao nhiêu lần, hạn chót vẫn là `12:00:02`, đảm bảo độ chính xác thời gian thực tuyệt đối.

### 7.2. Tại sao phải Rollback `sem_gate` khi bị Timeout ở `sem_mutex`?
Xem `src/client.c` dòng 272 – 281:
- Tiến trình đi qua Bước 1 (`sem_gate`) đã làm giảm giá trị `sem_gate` đi 1 và tăng `state->active_clients` lên 1.
- Khi đứng chờ ở Bước 2 (`sem_mutex`) quá `timeout_sec` giây và nhận `ETIMEDOUT`:
- Khác với khóa file của OS, **nhân Linux không tự động hoàn trả giá trị POSIX Semaphore khi một tiến trình gọi `_exit()`**.
- Do đó, trước khi `_exit(EXIT_FAILURE)`, tiến trình bắt buộc phải tự dọn dẹp phần mình đã chiếm ở Bước 1: giảm `active_clients` và gọi `safe_sem_post(sem_gate)`. Đây gọi là mẫu thiết kế **Transactional Resource Rollback** trong lập trình hệ thống.

---

## 8. GIẢI PHẪU CHỈ THỊ NGUYÊN TỬ PHẦN CỨNG CPU (ATOMIC FETCH-AND-ADD & CAS)

Trong `src/client.c` (dòng 258 – 268), ngay sau khi qua cổng `sem_gate` và trước khi vào `sem_mutex`:
```c
int current = __sync_add_and_fetch(&state->active_clients, 1);
{
    int prev_max;
    do {
        prev_max = state->max_active_clients;
        if (current <= prev_max) break;
    } while (!__sync_bool_compare_and_swap(
                &state->max_active_clients, prev_max, current));
}
```
- **Ý nghĩa bản chất**:
  - Giữa `sem_gate` và `sem_mutex` có tối đa $K$ tiến trình (ví dụ 3 tiến trình) cùng hoạt động song song mà chưa ai giữ `sem_mutex`.
  - Để đếm chính xác có bao nhiêu tiến trình đang ở trong cổng (`active_clients`) và tìm đỉnh cao nhất (`max_active_clients`) mà không cần tạo thêm một Semaphore khóa riêng, ta sử dụng **chỉ thị nguyên tử mức phần cứng CPU**:
    - `__sync_add_and_fetch`: Biên dịch ra lệnh Assembly `LOCK XADD` (cộng nguyên tử trên RAM).
    - `__sync_bool_compare_and_swap` (CAS): Biên dịch ra lệnh `LOCK CMPXCHG` — chỉ ghi kỷ lục mới `current` vào `max_active_clients` nếu giá trị trong RAM chưa bị nhân CPU khác sửa đổi kể từ lúc đọc `prev_max`.

---

## 9. BẢN CHẤT 7 BẤT BIẾN TOÁN HỌC (FORMAL CONCURRENCY INVARIANTS)

Cuối hàm `main` trong `src/client.c` (dòng 703 – 775), sau khi `waitpid()` thu hồi toàn bộ tiến trình con, tiến trình cha kiểm chứng 7 công thức bất biến trên Shared Memory:

1. **No Over-selling (`successful_orders <= total_capacity`)**: Chứng minh không bán vượt số vé kho có.
2. **Non-negative Stock (`tickets_left >= 0`)**: Chứng minh kho vé không bao giờ bị trừ âm.
3. **Gate Rate-limit (`max_active_clients <= gate_limit`)**: Chứng minh Counting Semaphore `/sem_ticket_gate` luôn chặn đúng giới hạn $K$ permits.
4. **Conservation of Mass (`successful_orders + tickets_left == total_capacity`)**: Định luật bảo toàn số lượng vé — chứng minh Binary Semaphore `/sem_ticket_mutex` bảo vệ phép trừ vé và phép tăng đơn thành công như một giao dịch nguyên tử (Atomic Transaction), không thất thoát 1 vé nào.
5. **R/W Mutual Exclusion (`rw_violations == 0`)**: Chứng minh giải thuật Courtois Readers-Writers bảo vệ tuyệt đối không cho Writer và Reader đụng độ nhau.
6. **Seat Mutual Exclusion (`double_booking_count == 0`)**: Chứng minh thuật toán cấp phát ghế First-Fit bên trong Vùng Găng không bao giờ cấp trùng 1 mã ghế cho 2 PID.
7. **Deadlock Prevention (`!simulate_deadlock || timeout_orders > 0`)**: Chứng minh `sem_timedwait()` giải cứu thành công toàn bộ các tiến trình bị nghẽn khi có sự cố treo khóa.

---
---

# PHẦN III: BỘ 12 CÂU HỎI VẤN ĐÁP XOÁY CỦA GIẢNG VIÊN & CÂU TRẢ LỜI MẪU ĐIỂM 10

**Câu 1: "Tại sao đồ án dùng `fork()` đa tiến trình với POSIX Named Semaphore (`sem_open`) mà không dùng luồng `pthread_mutex_t`?"**
> **Trả lời:** Các luồng (`pthread`) nằm trong cùng 1 tiến trình và dùng chung không gian địa chỉ nên mới dùng `pthread_mutex_t` mặc định được. Còn đề tài của nhóm là **Semaphores in IPC (Giao tiếp liên tiến trình)** giữa các tiến trình độc lập hoàn toàn trong Hệ điều hành (giữa tiến trình `bin/server` và hàng chục tiến trình con của `bin/client`). POSIX Named Semaphores (`sem_open`) được nhân Linux quản lý tập trung trong `/dev/shm/sem.*`, cho phép bất kỳ tiến trình độc lập nào cũng mở và đồng bộ với nhau qua tên định danh.

**Câu 2: "Sự khác nhau giữa Counting Semaphore và Binary Semaphore trong bài của em là gì?"**
> **Trả lời:**
> - **Binary Semaphore (`/sem_ticket_mutex`, `/sem_ticket_rmutex`, `/sem_ticket_log`)** khởi tạo bằng `1`, giá trị chỉ là `0` hoặc `1`, dùng để thực hiện **Loại trừ tương hỗ (Mutual Exclusion)** — chỉ cho đúng 1 tiến trình vào Vùng Găng.
> - **Counting Semaphore (`/sem_ticket_gate`)** khởi tạo bằng $K > 1$ (VD: $K = 3$), giá trị chạy từ `0` đến $K$, dùng để **Điều tiết lưu lượng (Rate Limiting / Resource Pool)** — cho phép tối đa $K$ tiến trình cùng đi qua cổng vào sảnh xử lý đồng thời.

**Câu 3: "Tại sao đã có `sem_mutex` bảo vệ kho vé rồi mà còn cần thêm `sem_gate` ở phía trước?"**
> **Trả lời:** Trong hệ thống đặt vé thực tế có tải đột biến lớn, nếu không có tầng Counting Semaphore `sem_gate` làm cổng kiểm soát lưu lượng (Admission Control) ở vòng ngoài, hàng nghìn tiến trình sẽ cùng tràn sâu vào hệ thống và dồn ứ toàn bộ ở một khóa `sem_mutex` duy nhất, gây bão chuyển ngữ cảnh (Context Switch Storm). `sem_gate` giúp điều tiết chỉ cho tối đa $K$ tiến trình vào đường ống xử lý tại một thời điểm.

**Câu 4: "Trong bài toán Readers-Writers, tại sao khi Reader thứ 2 vào lại không bị chặn bởi lệnh `sem_timedwait(sem_mutex)`?"**
> **Trả lời:** Vì lệnh `safe_sem_timedwait(sem_mutex, timeout_sec)` nằm bên trong điều kiện `if (state->readers_count == 1)`! Chỉ có Reader đầu tiên làm `readers_count` tăng từ $0 \rightarrow 1$ mới gọi `sem_timedwait(sem_mutex)` để chặn Writers. Khi Reader thứ 2 vào, `readers_count` tăng từ $1 \rightarrow 2$ ($\ne 1$), điều kiện `if` sai nên Reader thứ 2 bỏ qua hoàn toàn bước xin `sem_mutex` và đi thẳng vào đọc vé song song với Reader thứ nhất.

**Câu 5: "Tại sao trong `perform_reader_transaction` phải dùng thêm khóa `sem_rmutex`? Bỏ `sem_rmutex` đi có sao không?"**
> **Trả lời:** Tuyệt đối không bỏ được! Vì biến `state->readers_count` nằm trong Shared Memory nên chính nó là một Vùng Găng giữa các Readers. Nếu bỏ `sem_rmutex`, khi 2 Readers cùng vào lúc `readers_count == 0`, cả hai cùng tăng và có thể cùng nhìn thấy `readers_count == 1`, dẫn đến cả 2 Readers cùng gọi `sem_timedwait(sem_mutex)` — Reader 1 giữ khóa và làm Reader 2 bị treo cứng (Deadlock)! Hoặc lúc đi ra, 2 Readers trừ đè lên nhau làm `readers_count` không về được `0`, không ai mở khóa `sem_mutex` cho Writers.

**Câu 6: "Nếu đang có 3 Readers đọc vé trong phòng, đồng thời có 1 Writer đang đứng chờ mua vé ở ngoài, lúc đó có Reader thứ 4 mới đến thì ai được vào trước?"**
> **Trả lời:** Thuật toán em cài đặt là **First Readers-Writers Problem (Courtois 1971 — Ưu tiên Reader)**. Khi 3 Readers đang ở trong phòng, khóa `sem_mutex` đang bị nhóm Readers nắm giữ nên Writer phải đứng chờ ở cửa `sem_mutex`. Khi Reader thứ 4 đến, nó chỉ cần đi qua `sem_rmutex`, tăng `readers_count` lên `4` ($\ne 1$) nên vào đọc ngay lập tức cùng 3 Readers kia. Khi nào tất cả Readers rút hết (`readers_count == 0`) thì Writer mới được đánh thức.

**Câu 7: "Vậy nếu Readers cứ vào liên tục thì Writer bị đói tài nguyên (Starvation) sao? Em giải quyết thế nào?"**
> **Trả lời:** Đúng là trong lý thuyết thuần túy, First Readers-Writers có thể gây *Writer Starvation*. Trong SyncGate, em giải quyết nguy cơ treo vô hạn của Writer bằng 2 cơ chế:
> 1. Cổng Counting Semaphore `sem_gate` ở phía trước giới hạn tổng số tiến trình vào sảnh.
> 2. Writer sử dụng **`safe_sem_timedwait(sem_mutex, timeout_sec)`** thay vì `sem_wait()`. Nếu chờ quá ngưỡng `timeout_sec` giây mà chưa lấy được khóa, Writer sẽ bắt mã lỗi `ETIMEDOUT`, chủ động Rollback trả permit cổng `sem_gate` và kết thúc an toàn chứ không bao giờ làm treo hệ thống.

**Câu 8: "Nếu một tiến trình đã đi qua `sem_gate`, nhưng khi chờ ở `sem_mutex` bị `ETIMEDOUT` mà gọi `_exit()` luôn không gọi `sem_post(sem_gate)` thì xảy ra lỗi gì?"**
> **Trả lời:** Sẽ xảy ra lỗi nghiêm trọng là **Rò rỉ Permit của Semaphore (Semaphore Permit Leak)**! Nhân Linux không tự động tăng lại POSIX Semaphore khi tiến trình kết thúc. Nếu `gate_limit = 3` mà có 3 tiến trình bị timeout thoát luôn không gọi `sem_post(sem_gate)`, giá trị của `sem_gate` sẽ tụt về `0` vĩnh viễn và khóa chết cổng, không một tiến trình nào vào được nữa. Vì vậy trong code (`src/client.c` dòng 273–274), em bắt buộc phải Rollback: giảm `active_clients` và gọi `safe_sem_post(sem_gate)` trước khi `_exit()`.

**Câu 9: "Nếu một tiến trình lấy `sem_mutex` trước rồi mới lấy `sem_gate`, còn tiến trình khác lấy `sem_gate` trước rồi mới lấy `sem_mutex` thì chuyện gì xảy ra?"**
> **Trả lời:** Sẽ xảy ra **Deadlock do vi phạm thứ tự khóa (Circular Wait / Lock Ordering Violation)**! Ví dụ khi `gate_limit = 1`, tiến trình A giữ `sem_gate` chờ `sem_mutex`, trong khi tiến trình B giữ `sem_mutex` chờ `sem_gate` $\rightarrow$ cả hai chờ nhau vĩnh viễn. Do đó toàn bộ hệ thống của nhóm luôn tuân thủ thứ tự khóa một chiều nghiêm ngặt: `sem_gate` $\rightarrow$ `sem_rmutex` $\rightarrow$ `sem_mutex` $\rightarrow$ `sem_log`.

**Câu 10: "Tại sao trong `safe_sem_timedwait()` em lại dùng vòng lặp `while` kiểm tra `errno == EINTR`?"**
> **Trả lời:** Khi tiến trình đang ngủ chờ Semaphore trong nhân Linux (`TASK_INTERRUPTIBLE`), nếu có một tín hiệu POSIX (Signal) gửi tới tiến trình, nhân Linux sẽ đánh thức tiến trình dậy sớm để xử lý tín hiệu và khiến `sem_timedwait()` trả về `-1` với `errno = EINTR` (Interrupted System Call). Đây không phải lỗi hỏng khóa cũng chưa hết thời gian timeout, nên chuẩn lập trình hệ thống POSIX bắt buộc phải dùng vòng lặp `while` để tự động chờ tiếp cho đến khi lấy được khóa hoặc chạm mốc `ETIMEDOUT`.

**Câu 11: "Trong kịch bản 4 (Chống Deadlock), tại sao khi chạy 8 tiến trình với 5 vé, kết quả lại là `TICKETS: 4/5`, `SUCCESS: 1`, `FAILED (HẾT VÉ): 0`, `TIMEOUT: 7`?"**
> **Trả lời:**
> - Ban đầu kho có `5` vé.
> - Tiến trình đầu tiên (Worker #0) lấy được `sem_mutex` và bị giả lập giữ khóa lâu `sleep(4)` (4 giây).
> - 7 tiến trình còn lại (Worker #1..#7) chờ ở `sem_timedwait()` với ngưỡng **2 giây**. Sau 2 giây không lấy được khóa, cả 7 tiến trình nhận `ETIMEDOUT`, Rollback trả cổng `sem_gate` và thoát với trạng thái **`TIMEOUT` (`timeout_orders = 7`)**.
> - Vì 7 tiến trình này thoát do hết thời gian chờ khóa chứ **không phải do kho hết vé**, nên `FAILED (HẾT VÉ)` bằng `0`.
> - Sau 4 giây, Worker #0 hoàn tất mua 1 ghế (`A1`), làm `SUCCESS = 1` và số vé còn lại là `5 - 1 = 4` (`4/5`). Tổng số tiến trình khớp tuyệt đối: $1 + 0 + 7 = 8$.

**Câu 12: "Tại sao trong `client.c` tiến trình con lại gọi `_exit()` và `sem_close()` chứ không gọi `exit()` và `sem_unlink()`?"**
> **Trả lời:**
> - Tiến trình con gọi `_exit()` thay vì `exit()` để thoát trực tiếp ở tầng Kernel, tránh việc `exit()` của thư viện C flush đúp bộ đệm `stdio` kế thừa từ tiến trình cha làm in lặp dòng log.
> - Tiến trình con chỉ gọi `sem_close()` để đóng descriptor của riêng nó; tuyệt đối không gọi `sem_unlink()` vì `sem_unlink()` sẽ xóa file Semaphore khỏi `/dev/shm` của toàn Hệ điều hành trong khi Server và các tiến trình anh em khác vẫn đang sử dụng. Quyền `sem_unlink()` và `shm_unlink()` chỉ thuộc về Server Daemon khi tắt hệ thống.
