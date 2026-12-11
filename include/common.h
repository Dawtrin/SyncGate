/*
 * ============================================================================
 *  SyncGate — common.h
 *  Shared data contract between server and client processes.
 *
 *  This header defines:
 *    - IPC resource names (Shared Memory, Semaphores)
 *    - Configuration constants
 *    - Data structures: LogEvent, SystemState
 *    - Utility function prototypes
 * ============================================================================
 */

#ifndef SYNCGATE_COMMON_H
#define SYNCGATE_COMMON_H

#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>
#include <semaphore.h>
#include <errno.h>
#include <time.h>

/* ========================== Safe Semaphore Helpers ====================== */

/*
 * safe_sem_wait — Retries sem_wait() when interrupted by a signal (EINTR).
 * Returns 0 on success, -1 on a real error (logged to stderr).
 */
static inline int safe_sem_wait(sem_t *sem)
{
    while (sem_wait(sem) == -1) {
        if (errno == EINTR) continue;   /* Signal interrupted — retry */
        perror("safe_sem_wait");
        return -1;
    }
    return 0;
}

/*
 * safe_sem_timedwait — Waits on semaphore with an absolute timeout (in seconds).
 * Prevents deadlock and starvation if a process crashes or hangs in critical section.
 * Retries on EINTR without resetting the absolute deadline.
 *
 * Returns:
 *    0 on success
 *    ETIMEDOUT if the deadline expired
 *   -1 on other errors (logged to stderr)
 */
static inline int safe_sem_timedwait(sem_t *sem, int timeout_sec)
{
    if (timeout_sec <= 0) {
        return safe_sem_wait(sem);
    }

    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == -1) {
        perror("clock_gettime");
        return -1;
    }
    ts.tv_sec += timeout_sec;

    while (sem_timedwait(sem, &ts) == -1) {
        if (errno == EINTR) continue;   /* Signal interrupted — retry with same abs deadline */
        if (errno == ETIMEDOUT) {
            return ETIMEDOUT;           /* Timed out */
        }
        perror("safe_sem_timedwait");
        return -1;
    }
    return 0;
}

/*
 * safe_sem_post — Posts to a semaphore with error checking.
 * Returns 0 on success, -1 on error (logged to stderr).
 */
static inline int safe_sem_post(sem_t *sem)
{
    if (sem_post(sem) == -1) {
        perror("safe_sem_post");
        return -1;
    }
    return 0;
}

/* ========================== IPC Resource Names ========================== */

#define SHM_BACKING_NAME        "/shm_ticket_service"
#define SEM_MUTEX_NAME          "/sem_ticket_mutex"
#define SEM_GATE_NAME           "/sem_ticket_gate"
#define SEM_LOG_NAME            "/sem_ticket_log"
#define SEM_READERS_MUTEX_NAME  "/sem_ticket_rmutex"

/* ========================== Configuration =============================== */

#define MAX_SEATS           32      /* Max physical seat inventory capacity  */
#define LOG_BUFFER_SIZE     300     /* Circular log buffer capacity (holds 300 events) */
#define JSON_PATH           "runtime/state.json"
#define SERVER_POLL_MS      500     /* Server main-loop interval (ms)        */

/* Default values (used if arguments not provided) */
#define DEFAULT_TICKETS     5
#define DEFAULT_GATE_LIMIT  3
#define DEFAULT_SYNC        1
#define DEFAULT_CLIENTS     30
#define DEFAULT_TIMEOUT_SEC 3       /* Default timeout for sem_timedwait (seconds) */
#define MAX_CLIENTS         500     /* Upper safety bound to prevent fork bomb */

/* Priority levels for VIP Queue */
#define PRIORITY_VIP        1       /* High priority (VIP customer)          */
#define PRIORITY_STANDARD   2       /* Normal priority (Regular customer)    */

/* Race condition amplification delay (microseconds) for sync=0 demo */
#define RACE_DELAY_US       1000    /* 1ms delay between read and write      */

/* ========================== Action Strings ============================== */

#define ACTION_ENTER_GATE   "ENTER_GATE"
#define ACTION_EXIT_GATE    "EXIT_GATE"
#define ACTION_ACQUIRE_LOCK "ACQUIRE_LOCK"
#define ACTION_RELEASE_LOCK "RELEASE_LOCK"
#define ACTION_BOOK_SUCCESS "BOOK_SUCCESS"
#define ACTION_OUT_OF_STOCK "OUT_OF_STOCK"
#define ACTION_READ_STOCK   "READ_STOCK"
#define ACTION_TIMEOUT      "TIMEOUT"
#define ACTION_VIP_ENQUEUE  "VIP_ENQUEUE"
#define ACTION_COLLISION    "COLLISION"

/* ========================== Data Structures ============================= */

/*
 * SeatStatus — Lifecycle states of a physical seat in the inventory.
 */
typedef enum {
    SEAT_FREE      = 0,     /* Seat is vacant and available for booking     */
    SEAT_HELD      = 1,     /* Seat is temporarily held during payment      */
    SEAT_BOOKED    = 2,     /* Seat successfully confirmed and assigned     */
    SEAT_COLLIDED  = 3      /* Double-booked! (Observed only during sync=0) */
} SeatStatus;

/*
 * Seat — Represents an explicit seat resource in Shared Memory.
 */
typedef struct {
    int         seat_id;            /* 1-based seat number (e.g., A1=1, A2=2) */
    char        seat_code[8];       /* Formatted code string: "A1", "A2", etc */
    SeatStatus  status;             /* SEAT_FREE, SEAT_BOOKED, SEAT_COLLIDED  */
    pid_t       owner_pid;          /* PID of client who owns this seat       */
    int         is_vip;             /* 1 if booked by a VIP customer          */
    long long   booked_at_us;       /* Timestamp of successful booking        */
    int         collision_count;    /* Number of race-condition double-books  */
} Seat;

/*
 * BookingRequest — Unit element stored in the Shared Priority Min-Heap.
 */
typedef struct {
    pid_t       pid;                /* Requesting process ID                 */
    int         priority;           /* 1=VIP, 2=Standard (lower number = higher priority) */
    long long   arrival_us;         /* Arrival timestamp for FIFO tie-breaker*/
} BookingRequest;

/*
 * PriorityQueue — Array-based Binary Min-Heap residing in Shared Memory.
 * Guaranteed zero-pointer, strictly bounded, and IPC-safe.
 */
typedef struct {
    int             size;
    BookingRequest  heap[MAX_CLIENTS];
} PriorityQueue;

/*
 * LogEvent — A single audit record in the circular buffer.
 *
 * Each transaction step produces one LogEvent entry.
 * Timestamp is stored in microseconds since epoch for high-resolution
 * ordering of concurrent events.
 */
typedef struct {
    long long   timestamp;          /* Microseconds since epoch              */
    pid_t       pid;                /* Process ID of the acting client       */
    char        action[32];         /* Action string (e.g. "BOOK_SUCCESS")   */
    int         remaining_tickets;  /* Inventory snapshot after this action  */
} LogEvent;

/*
 * SystemState — The complete shared state residing in POSIX Shared Memory.
 *
 * Mapped into every process's address space via mmap().
 */
typedef struct {
    int         is_active;
    int         sync_enabled;

    int         total_capacity;
    int         tickets_left;

    int         successful_orders;
    int         failed_orders;
    int         timeout_orders;     /* Timed out requests via sem_timedwait  */
    int         vip_orders;         /* Successful VIP reservations           */

    int         active_clients;
    int         max_active_clients;
    int         gate_limit;

    /* Readers-Writers Synchronization State */
    int         readers_count;      /* Current active concurrent readers     */
    int         max_active_readers; /* Peak concurrent readers observed     */
    long        total_reads;        /* Total read operations performed       */
    int         rw_violations;      /* Mutual exclusion violations (writer & reader collide) */

    /* Data Structures: Explicit Seat Array & Allocation */
    int         total_seats;
    Seat        seats[MAX_SEATS];
    int         double_booking_count; /* Detected double-booking anomalies  */

    /* Data Structures: Shared Priority Queue (Min-Heap) */
    PriorityQueue pqueue;

    long        total_requests;

    int         log_head;
    long        total_log_events;   /* Total log events written (for snapshot) */
    LogEvent    logs[LOG_BUFFER_SIZE];
} SystemState;

/* ========================== Utility Prototypes =========================== */

/*
 * Priority Queue (Min-Heap) Operations in Shared Memory
 */
void pq_init(PriorityQueue *pq);
int  pq_push(PriorityQueue *pq, pid_t pid, int priority, long long arrival_us);
int  pq_pop(PriorityQueue *pq, BookingRequest *out);
int  pq_peek(const PriorityQueue *pq, BookingRequest *out);

/*
 * Explicit Seat Allocation Algorithms
 */
void init_seat_inventory(SystemState *state, int total_seats);
int  allocate_seat_synchronized(SystemState *state, pid_t pid, int is_vip, Seat *out_seat);
int  allocate_seat_unsynchronized(SystemState *state, pid_t pid, Seat *out_seat);

/*
 * get_timestamp_us - Returns current time in microseconds since epoch.
 */
long long get_timestamp_us(void);

/*
 * log_event - Writes one LogEvent into the circular buffer.
 *
 * IMPORTANT: This function must be called within the Binary Semaphore
 * critical section when sync_enabled = 1, because it modifies log_head
 * and the logs[] array in shared memory.
 *
 * Parameters:
 *   state  - Pointer to the shared SystemState
 *   pid    - PID of the process generating the event
 *   action - Action string (use ACTION_* macros)
 */
void log_event(SystemState *state, pid_t pid, const char *action);

/*
 * write_json_snapshot - Exports the current SystemState to a JSON file.
 *
 * Called periodically by the server to feed the web dashboard.
 * Includes system metrics and the most recent log entries.
 *
 * Parameters:
 *   state    - Pointer to the shared SystemState
 *   filepath - Output JSON file path (e.g. "runtime/state.json")
 */
void write_json_snapshot(const SystemState *state, const char *filepath);

/*
 * format_timestamp - Converts microsecond timestamp to human-readable string.
 *
 * Output format: "HH:MM:SS.uuuuuu"
 *
 * Parameters:
 *   timestamp_us - Microseconds since epoch
 *   buf          - Output buffer
 *   buf_size     - Size of output buffer
 */
void format_timestamp(long long timestamp_us, char *buf, size_t buf_size);

#endif /* SYNCGATE_COMMON_H */
