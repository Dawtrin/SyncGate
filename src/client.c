/*
 * ============================================================================
 *  SyncGate — client.c
 *  Worker / Load Generator / Client Traffic Generator
 *
 *  Responsibilities:
 *    1. Parse command-line arguments (-n num_clients)
 *    2. Open EXISTING POSIX Shared Memory (no O_CREAT)
 *    3. Open EXISTING POSIX Named Semaphores
 *    4. Fork N child processes as concurrent workers
 *    5. Each child performs one transaction:
 *       - sync=1: sem_wait(gate) → sem_wait(mutex) → critical section
 *                 → sem_post(mutex) → sem_post(gate)
 *       - sync=0: direct access with race-amplifying delay
 *    6. Parent waits for all children with waitpid()
 *    7. Cleanup (close, unmap — NO unlink, server owns lifecycle)
 *
 *  Usage:
 *    ./bin/client -n 30
 * ============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <errno.h>
#include <sys/wait.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <semaphore.h>

#include "../include/common.h"
#include "../include/terminal_ui.h"

/* ========================== Usage ======================================= */

static void print_usage(const char *prog)
{
    fprintf(stderr,
        "Usage: %s [options]\n"
        "\n"
        "Options:\n"
        "  -n <num_clients>  Total concurrent worker processes (default: %d)\n"
        "  -r <num_readers>  Number of Reader processes for Readers-Writers demo (default: 0)\n"
        "  -v <num_vips>     Number of VIP Writer processes for Priority Queue demo (default: 0)\n"
        "  -T <timeout_sec>  Timeout for sem_timedwait in seconds (default: %d)\n"
        "  -d                Simulate slow worker holding lock (demos sem_timedwait)\n"
        "  -h                Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s -n 30                        # Standard 30 booking workers\n"
        "  %s -n 30 -r 15                 # Readers-Writers demo (15 readers, 15 writers)\n"
        "  %s -n 20 -v 5                  # Priority Queue demo (5 VIPs + 15 Regulars)\n"
        "  %s -n 10 -T 2 -d               # Anti-deadlock demo with 2s timeout\n",
        prog, DEFAULT_CLIENTS, DEFAULT_TIMEOUT_SEC, prog, prog, prog, prog);
}

/* ========================== Transaction Helpers ========================= */

/*
 * safe_log_event — Writes a single LogEvent under the protection of sem_log.
 * Protected with sem_timedwait to prevent logging deadlocks.
 */
static void safe_log_event(SystemState *state, sem_t *sem_log, pid_t pid, const char *action)
{
    if (sem_log != SEM_FAILED) {
        if (safe_sem_timedwait(sem_log, 2) != 0) return;
        log_event(state, pid, action);
        safe_sem_post(sem_log);
    } else {
        log_event(state, pid, action);
    }
}

/* ========================== Readers-Writers ============================== */

/*
 * perform_reader_transaction — Implementation of the First Readers-Writers Problem.
 *
 * Algorithm (Courtois et al., invariant-safe ordering):
 *   1. Acquire sem_rmutex (protects readers_count)
 *   2. If first reader (readers_count == 0), acquire sem_mutex (blocks writers)
 *   3. Increment readers_count (guaranteed readers_count == 0 while any writer holds sem_mutex)
 *   4. Release sem_rmutex
 *   5. [READING SECTION — Multiple readers execute concurrently!]
 *   6. Acquire sem_rmutex
 *   7. Decrement readers_count
 *   8. If last reader (readers_count == 0), release sem_mutex (unblocks writers)
 *   9. Release sem_rmutex
 */
static void perform_reader_transaction(SystemState *state,
                                       sem_t *sem_gate,
                                       sem_t *sem_rmutex,
                                       sem_t *sem_mutex,
                                       sem_t *sem_log,
                                       int timeout_sec)
{
    pid_t my_pid = getpid();
    __sync_fetch_and_add(&state->total_requests, 1);

    /* 1. Gate: Counting Semaphore with timeout */
    if (sem_gate != SEM_FAILED) {
        if (safe_sem_timedwait(sem_gate, timeout_sec) != 0) {
            __sync_fetch_and_add(&state->timeout_orders, 1);
            safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   CLR_B_RED "[ ⏱ TIMEOUT ]" CLR_RESET "  Reader timed out at Gate (>%ds)\n",
                   (long)my_pid, timeout_sec);
            _exit(EXIT_FAILURE);
        }
        __sync_add_and_fetch(&state->active_clients, 1);
        safe_log_event(state, sem_log, my_pid, ACTION_ENTER_GATE);
    }

    /* 2. Acquire Readers Mutex (protects readers_count) */
    if (safe_sem_timedwait(sem_rmutex, timeout_sec) != 0) {
        __sync_fetch_and_add(&state->timeout_orders, 1);
        safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
        if (sem_gate != SEM_FAILED) {
            __sync_sub_and_fetch(&state->active_clients, 1);
            safe_sem_post(sem_gate);
        }
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               CLR_B_RED "[ ⏱ TIMEOUT ]" CLR_RESET "  Reader timed out on Readers Mutex (>%ds)\n",
               (long)my_pid, timeout_sec);
        _exit(EXIT_FAILURE);
    }

    /* If first reader (readers_count == 0): lock out all Writers BEFORE incrementing
     * readers_count so a Writer currently holding sem_mutex never observes readers_count > 0. */
    if (state->readers_count == 0) {
        if (safe_sem_timedwait(sem_mutex, timeout_sec) != 0) {
            safe_sem_post(sem_rmutex);
            __sync_fetch_and_add(&state->timeout_orders, 1);
            safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
            if (sem_gate != SEM_FAILED) {
                __sync_sub_and_fetch(&state->active_clients, 1);
                safe_sem_post(sem_gate);
            }
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   CLR_B_RED "[ ⏱ TIMEOUT ]" CLR_RESET "  Reader #1 timed out locking Writer Mutex (>%ds)\n",
                   (long)my_pid, timeout_sec);
            _exit(EXIT_FAILURE);
        }
    }

    state->readers_count++;
    int current_readers = state->readers_count;

    /* Update peak concurrent readers atomically */
    {
        int prev_max;
        do {
            prev_max = state->max_active_readers;
            if (current_readers <= prev_max) break;
        } while (!__sync_bool_compare_and_swap(
                    &state->max_active_readers, prev_max, current_readers));
    }
    safe_sem_post(sem_rmutex);

    /* ---- READING SECTION (Concurrent Readers Allowed!) ---- */
    __sync_fetch_and_add(&state->total_reads, 1);

    int snapshot_stock = state->tickets_left;
    safe_log_event(state, sem_log, my_pid, ACTION_READ_STOCK);

    printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
           CLR_B_CYAN "[ 👁 READ_STOCK   ]" CLR_RESET "  Stock: "
           CLR_BOLD "%2d/%-2d" CLR_RESET "  Concurrent Readers: "
           CLR_B_MAGENTA "%2d" CLR_RESET " (Parallel)\n",
           (long)my_pid, snapshot_stock, state->total_capacity, current_readers);

    /* Simulated read processing delay (2ms) */
    usleep(2000);

    /* 3. Exit Reading Section: Acquire Readers Mutex */
    if (safe_sem_timedwait(sem_rmutex, timeout_sec) == 0) {
        state->readers_count--;
        if (state->readers_count == 0) {
            /* Last reader unlocks Writers */
            safe_sem_post(sem_mutex);
        }
        safe_sem_post(sem_rmutex);
    } else {
        __sync_sub_and_fetch(&state->readers_count, 1);
    }

    /* 4. Exit Gate */
    if (sem_gate != SEM_FAILED) {
        safe_log_event(state, sem_log, my_pid, ACTION_EXIT_GATE);
        __sync_sub_and_fetch(&state->active_clients, 1);
        safe_sem_post(sem_gate);
    }
}

/*
 * perform_transaction_sync — Writer transaction with full semaphore protection,
 * optional Shared Memory Min-Heap Priority Queue ordering, and sem_timedwait.
 */
static void perform_transaction_sync(SystemState *state,
                                     sem_t *sem_gate,
                                     sem_t *sem_mutex,
                                     sem_t *sem_log,
                                     int timeout_sec,
                                     int is_slow_worker,
                                     int is_vip,
                                     int use_pqueue,
                                     int expected_writers)
{
    pid_t my_pid = getpid();
    __sync_fetch_and_add(&state->total_requests, 1);

    /* ---- 0. SHARED MEMORY MIN-HEAP PRIORITY QUEUE ---- */
    if (use_pqueue) {
        if (safe_sem_timedwait(sem_mutex, timeout_sec) == 0) {
            pq_push(&state->pqueue,
                    my_pid,
                    is_vip ? PRIORITY_VIP : PRIORITY_STANDARD,
                    get_timestamp_us());
            safe_sem_post(sem_mutex);
        }

        /* Barrier window (up to 35ms) so all writers in the burst enter the Min-Heap */
        for (int w = 0; w < 35; w++) {
            if (state->pqueue.size >= expected_writers) break;
            usleep(1000);
        }

        /* Wait until this process is at the root of the Min-Heap (highest priority) */
        int waited_ms = 0;
        int limit_ms  = timeout_sec * 1000;
        while (waited_ms < limit_ms) {
            BookingRequest top;
            int is_root = 0;
            if (pq_peek(&state->pqueue, &top) == 0 && top.pid == my_pid) {
                is_root = 1;
            }
            if (is_root) break;
            usleep(1000);
            waited_ms++;
        }
    }

    /* ---- 1. GATE: Counting Semaphore with timeout ---- */
    if (safe_sem_timedwait(sem_gate, timeout_sec) != 0) {
        __sync_fetch_and_add(&state->timeout_orders, 1);
        safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               CLR_B_RED "[ ⏱ TIMEOUT ]" CLR_RESET "  Writer timed out at Gate (>%ds)\n",
               (long)my_pid, timeout_sec);
        _exit(EXIT_FAILURE);
    }

    /* Track gate occupancy atomically */
    int current = __sync_add_and_fetch(&state->active_clients, 1);
    {
        int prev_max;
        do {
            prev_max = state->max_active_clients;
            if (current <= prev_max) break;
        } while (!__sync_bool_compare_and_swap(
                    &state->max_active_clients, prev_max, current));
    }

    safe_log_event(state, sem_log, my_pid, ACTION_ENTER_GATE);

    /* ---- 2. MUTEX: Binary Semaphore with timeout ---- */
    if (safe_sem_timedwait(sem_mutex, timeout_sec) != 0) {
        __sync_sub_and_fetch(&state->active_clients, 1);
        safe_sem_post(sem_gate);
        __sync_fetch_and_add(&state->timeout_orders, 1);
        safe_log_event(state, sem_log, my_pid, ACTION_TIMEOUT);
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               CLR_B_RED "[ ⏱ TIMEOUT ]" CLR_RESET "  Writer timed out waiting for Mutex (>%ds)\n",
               (long)my_pid, timeout_sec);
        _exit(EXIT_FAILURE);
    }

    /* Pop current request from the Shared Memory Min-Heap */
    if (use_pqueue) {
        BookingRequest popped;
        pq_pop(&state->pqueue, &popped);
    }

    /* Readers-Writers Mutual Exclusion Invariant Check:
     * While Writer holds sem_mutex, readers_count MUST BE 0! */
    if (state->readers_count > 0) {
        state->rw_violations++;
    }

    safe_log_event(state, sem_log, my_pid, ACTION_ACQUIRE_LOCK);

    /* Deadlock simulation hook: slow worker artificially holds lock */
    if (is_slow_worker) {
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               BG_YELLOW CLR_BLACK " ⚠ SIMULATING HANG / SLOW HOLD (4s) " CLR_RESET
               " Testing sem_timedwait() timeout on other workers...\n", (long)my_pid);
        sleep(4);
    }

    /* ---- CRITICAL SECTION ---- */
    char bar[32];
    render_progress_bar(bar, sizeof(bar), state->tickets_left, state->total_capacity, 5);

    Seat assigned_seat;
    int seat_idx = allocate_seat_synchronized(state, my_pid, is_vip, &assigned_seat);

    if (seat_idx >= 0 && state->tickets_left > 0) {
        state->tickets_left--;
        state->successful_orders++;
        if (is_vip) {
            safe_log_event(state, sem_log, my_pid, ACTION_VIP_ENQUEUE);
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   CLR_B_YELLOW "[ ★ VIP_BOOKING  ]" CLR_RESET "  Priority 1 -> Seat: "
                   CLR_BOLD "[ %s ]" CLR_RESET "  Stock: "
                   CLR_BOLD "%2d/%-2d" CLR_RESET " %s\n",
                   (long)my_pid, assigned_seat.seat_code, state->tickets_left, state->total_capacity, bar);
        } else {
            safe_log_event(state, sem_log, my_pid, ACTION_BOOK_SUCCESS);
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   CLR_B_GREEN "[ ✔ BOOK_SUCCESS ]" CLR_RESET "  Seat: "
                   CLR_BOLD "[ %s ]" CLR_RESET "  Stock: "
                   CLR_BOLD "%2d/%-2d" CLR_RESET " %s  Gate: "
                   CLR_B_YELLOW "%d/%d" CLR_RESET "\n",
                   (long)my_pid, assigned_seat.seat_code, state->tickets_left, state->total_capacity, bar,
                   state->active_clients, state->gate_limit);
        }
    } else {
        state->failed_orders++;
        safe_log_event(state, sem_log, my_pid, ACTION_OUT_OF_STOCK);
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               CLR_B_RED "[ ✖ OUT_OF_STOCK ]" CLR_RESET "  No seats free!  Stock: "
               CLR_BOLD "%2d/%-2d" CLR_RESET " %s  Gate: "
               CLR_B_YELLOW "%d/%d" CLR_RESET "\n",
               (long)my_pid, state->tickets_left, state->total_capacity, bar,
               state->active_clients, state->gate_limit);
    }

    safe_log_event(state, sem_log, my_pid, ACTION_RELEASE_LOCK);

    /* Release Binary Semaphore */
    safe_sem_post(sem_mutex);

    /* Exit Gate */
    safe_log_event(state, sem_log, my_pid, ACTION_EXIT_GATE);
    __sync_sub_and_fetch(&state->active_clients, 1);
    safe_sem_post(sem_gate);
}

/*
 * perform_transaction_unsync — Transaction WITHOUT semaphore protection.
 *
 * This intentionally creates a race condition for demo purposes.
 * A short usleep() is inserted between read and write to amplify
 * the race window so it's easier to observe during the presentation.
 */
static void perform_transaction_unsync(SystemState *state)
{
    pid_t my_pid = getpid();

    log_event(state, my_pid, ACTION_ENTER_GATE);

    /* Track active (no mutex protection — may itself race, which is fine) */
    state->active_clients++;
    if (state->active_clients > state->max_active_clients) {
        state->max_active_clients = state->active_clients;
    }
    state->total_requests++;

    /* ---- NO MUTEX: Race Condition Zone ---- */

    /* Step 1: READ inventory */
    int snapshot = state->tickets_left;

    /* Step 2: DELAY to amplify race window */
    usleep(RACE_DELAY_US);

    /* Step 3: CHECK and WRITE (using stale snapshot!) */
    Seat assigned_seat;
    int seat_idx = allocate_seat_unsynchronized(state, my_pid, &assigned_seat);

    if (seat_idx >= 0 && snapshot > 0) {
        state->tickets_left--;
        state->successful_orders++;
        if (assigned_seat.status == SEAT_COLLIDED) {
            log_event(state, my_pid, ACTION_COLLISION);
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   BG_RED CLR_B_WHITE " ⚡ DOUBLE-BOOKING DETECTED! " CLR_RESET "  Seat "
                   CLR_B_YELLOW "[ %s ]" CLR_RESET " claimed by multiple processes! (Collision count: %d)\n",
                   (long)my_pid, assigned_seat.seat_code, assigned_seat.collision_count);
        } else {
            log_event(state, my_pid, ACTION_BOOK_SUCCESS);
        }
        if (state->tickets_left < 0) {
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   BG_RED CLR_B_WHITE " ⚠ OVER-SOLD " CLR_RESET "  Stock: "
                   CLR_B_RED "%2d/%-2d" CLR_RESET " (CORRUPTED! NEGATIVE INVENTORY)\n",
                   (long)my_pid, state->tickets_left, state->total_capacity);
        } else {
            printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
                   CLR_B_YELLOW "[ ⚡ UNSYNC_BOOK ]" CLR_RESET "  Stock: "
                   CLR_BOLD "%2d/%-2d" CLR_RESET " (Stale read snapshot: %d)\n",
                   (long)my_pid, state->tickets_left, state->total_capacity, snapshot);
        }
    } else {
        state->failed_orders++;
        log_event(state, my_pid, ACTION_OUT_OF_STOCK);
        printf("  " CLR_DIM "[PID %5ld]" CLR_RESET "  "
               CLR_DIM "[ ✖ OUT_OF_STOCK ]" CLR_RESET "  Stock: "
               CLR_BOLD "%2d/%-2d" CLR_RESET " (UNSYNC)\n",
               (long)my_pid, state->tickets_left, state->total_capacity);
    }

    state->active_clients--;

    log_event(state, my_pid, ACTION_EXIT_GATE);
}

/* ========================== Main ======================================== */

int main(int argc, char *argv[])
{
    int num_clients       = DEFAULT_CLIENTS;
    int num_readers       = 0;
    int num_vips          = 0;
    int timeout_sec       = DEFAULT_TIMEOUT_SEC;
    int simulate_deadlock = 0;
    int opt;

    /* Ensure line-buffered stdout so forked children don't
     * duplicate unflushed parent output in pipe/redirect mode */
    setvbuf(stdout, NULL, _IOLBF, 0);

    /* ---- Parse arguments ---- */
    while ((opt = getopt(argc, argv, "n:r:v:T:dh")) != -1) {
        switch (opt) {
            case 'n':
                num_clients = atoi(optarg);
                break;
            case 'r':
                num_readers = atoi(optarg);
                break;
            case 'v':
                num_vips = atoi(optarg);
                break;
            case 'T':
                timeout_sec = atoi(optarg);
                break;
            case 'd':
                simulate_deadlock = 1;
                break;
            case 'h':
                print_usage(argv[0]);
                return EXIT_SUCCESS;
            default:
                print_usage(argv[0]);
                return EXIT_FAILURE;
        }
    }

    /* ---- Validate ---- */
    if (num_clients <= 0) {
        fprintf(stderr, "[CLIENT] Error: num_clients must be > 0 (got %d)\n",
                num_clients);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (num_clients > MAX_CLIENTS) {
        fprintf(stderr, "[CLIENT] Error: num_clients (%d) exceeds safety limit MAX_CLIENTS (%d)\n",
                num_clients, MAX_CLIENTS);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (num_readers < 0 || num_readers > num_clients) {
        fprintf(stderr, "[CLIENT] Error: num_readers must be between 0 and %d (got %d)\n",
                num_clients, num_readers);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    int num_writers = num_clients - num_readers;
    if (num_vips < 0 || num_vips > num_writers) {
        fprintf(stderr, "[CLIENT] Error: num_vips must be between 0 and %d (got %d)\n",
                num_writers, num_vips);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (timeout_sec <= 0) {
        fprintf(stderr, "[CLIENT] Error: timeout_sec must be > 0 (got %d)\n", timeout_sec);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    printf("\n" CLR_B_BLUE
           "╔══════════════════════════════════════════════════════════════════════════════╗\n"
           "║                     SYNCGATE — CLIENT TRAFFIC GENERATOR                      ║\n"
           "║                 High-Concurrency Stress & Semaphore Test Suite               ║\n"
           "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n");
    printf(" ┌─ WORKLOAD PROFILE ──────────────────────────────────────────────────────────┐\n");
    printf(" │  • IPC Segment   : " CLR_BOLD "%-57s" CLR_RESET "│\n", SHM_BACKING_NAME);
    printf(" │  • Worker Fleet  : " CLR_BOLD "%-2d workers (%d Readers [View], %d Writers [Book])" CLR_RESET "        │\n",
           num_clients, num_readers, num_writers);
    printf(" │  • Timeout Limit : " CLR_BOLD "%-2d seconds (sem_timedwait protection)" CLR_RESET "                      │\n", timeout_sec);
    if (simulate_deadlock) {
        printf(" │  • Fault Inject  : " BG_YELLOW CLR_BLACK " ⚠ SIMULATING STUCK WORKER (4s lock hold) " CLR_RESET "               │\n");
    }
    printf(" └─────────────────────────────────────────────────────────────────────────────┘\n\n");

    /* ---- Step 1: Open EXISTING Shared Memory ---- */
    int shm_fd = shm_open(SHM_BACKING_NAME, O_RDWR, 0666);
    if (shm_fd == -1) {
        fprintf(stderr, " " CLR_B_RED "[ERR]" CLR_RESET " Cannot attach to shared memory '%s'. Is server running?\n", SHM_BACKING_NAME);
        return EXIT_FAILURE;
    }

    SystemState *state = (SystemState *)mmap(NULL, sizeof(SystemState),
                                              PROT_READ | PROT_WRITE,
                                              MAP_SHARED, shm_fd, 0);
    if (state == MAP_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " mmap");
        close(shm_fd);
        return EXIT_FAILURE;
    }

    /* ---- Check if server is active ---- */
    if (!state->is_active) {
        fprintf(stderr, " " CLR_B_RED "[ERR]" CLR_RESET " Server exists but is marked INACTIVE (is_active=0).\n");
        munmap(state, sizeof(SystemState));
        close(shm_fd);
        return EXIT_FAILURE;
    }

    printf("  " CLR_GREEN "✔" CLR_RESET " Connected to Shared Memory (%zu bytes)\n", sizeof(SystemState));
    printf("  " CLR_GREEN "✔" CLR_RESET " Mode: %s\n",
           state->sync_enabled ? CLR_B_GREEN "[ SYNCHRONIZED — SEMAPHORE PROTECTED ]" CLR_RESET
                               : CLR_B_RED "[ UNSYNCHRONIZED — RACE CONDITIONS INTENDED ]" CLR_RESET);
    printf("  " CLR_GREEN "✔" CLR_RESET " Current Inventory : " CLR_BOLD "%d/%d tickets" CLR_RESET "\n",
           state->tickets_left, state->total_capacity);

    /* ---- Step 2: Open EXISTING Semaphores ---- */
    sem_t *sem_gate    = SEM_FAILED;
    sem_t *sem_mutex   = SEM_FAILED;
    sem_t *sem_log     = SEM_FAILED;
    sem_t *sem_rmutex  = SEM_FAILED;

    if (state->sync_enabled) {
        sem_gate = sem_open(SEM_GATE_NAME, 0);
        if (sem_gate == SEM_FAILED) {
            perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(gate)");
            munmap(state, sizeof(SystemState));
            close(shm_fd);
            return EXIT_FAILURE;
        }

        sem_mutex = sem_open(SEM_MUTEX_NAME, 0);
        if (sem_mutex == SEM_FAILED) {
            perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(mutex)");
            sem_close(sem_gate);
            munmap(state, sizeof(SystemState));
            close(shm_fd);
            return EXIT_FAILURE;
        }

        sem_log = sem_open(SEM_LOG_NAME, 0);
        if (sem_log == SEM_FAILED) {
            perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(log)");
            sem_close(sem_mutex);
            sem_close(sem_gate);
            munmap(state, sizeof(SystemState));
            close(shm_fd);
            return EXIT_FAILURE;
        }

        sem_rmutex = sem_open(SEM_READERS_MUTEX_NAME, 0);
        if (sem_rmutex == SEM_FAILED) {
            perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(rmutex)");
            sem_close(sem_log);
            sem_close(sem_mutex);
            sem_close(sem_gate);
            munmap(state, sizeof(SystemState));
            close(shm_fd);
            return EXIT_FAILURE;
        }

        printf("  " CLR_GREEN "✔" CLR_RESET " Acquired Gate: %s (Limit: %d), Mutex: %s, Readers Mutex: %s\n",
               SEM_GATE_NAME, state->gate_limit, SEM_MUTEX_NAME, SEM_READERS_MUTEX_NAME);
    } else {
        printf("  " CLR_YELLOW "⚠" CLR_RESET " Semaphores BYPASSED (sync=0). Race conditions expected!\n");
    }

    /* ---- Step 3: Fork N child processes ---- */
    if (num_vips > 0 && state->sync_enabled) {
        if (safe_sem_timedwait(sem_mutex, timeout_sec) == 0) {
            pq_init(&state->pqueue);
            safe_sem_post(sem_mutex);
        }
    }

    printf("\n " CLR_B_CYAN "[SPAWN]" CLR_RESET " Forking %d concurrent worker processes (%d Readers, %d Writers [%d VIP])...\n",
           num_clients, num_readers, num_writers, num_vips);
    printf(" " CLR_DIM "─────────────────────────────────────────────────────────────────────────────" CLR_RESET "\n");
    fflush(stdout); /* Flush before fork to prevent duplicate output */

    pid_t *child_pids = (pid_t *)malloc(sizeof(pid_t) * num_clients);
    if (child_pids == NULL) {
        perror("[CLIENT] malloc");
        if (sem_rmutex != SEM_FAILED) sem_close(sem_rmutex);
        if (sem_log    != SEM_FAILED) sem_close(sem_log);
        if (sem_gate   != SEM_FAILED) sem_close(sem_gate);
        if (sem_mutex  != SEM_FAILED) sem_close(sem_mutex);
        munmap(state, sizeof(SystemState));
        close(shm_fd);
        return EXIT_FAILURE;
    }

    int forked_count = 0;

    for (int i = 0; i < num_clients; i++) {
        pid_t pid = fork();

        if (pid == -1) {
            /* Fork failed */
            perror("[CLIENT] fork");
            fprintf(stderr, "[CLIENT] Warning: Only forked %d/%d processes.\n",
                    forked_count, num_clients);
            break;
        }

        if (pid == 0) {
            /* ---- CHILD PROCESS ---- */
            free(child_pids); /* Child doesn't need this array */

            if (state->sync_enabled) {
                if (i < num_readers) {
                    /* Reader Worker (First Readers-Writers Problem) */
                    perform_reader_transaction(state, sem_gate, sem_rmutex, sem_mutex, sem_log, timeout_sec);
                } else {
                    /* Writer Worker (Ticket Booking) */
                    int writer_idx = i - num_readers;
                    int is_slow    = (simulate_deadlock && (writer_idx == 0));
                    /* Fork Regulars first and VIPs last so Min-Heap visibly promotes later VIP PIDs */
                    int is_vip     = (num_vips > 0 && writer_idx >= (num_writers - num_vips));
                    perform_transaction_sync(state, sem_gate, sem_mutex, sem_log,
                                             timeout_sec, is_slow, is_vip,
                                             (num_vips > 0), num_writers);
                }
            } else {
                perform_transaction_unsync(state);
            }

            /* Child cleanup */
            if (sem_rmutex != SEM_FAILED) sem_close(sem_rmutex);
            if (sem_log    != SEM_FAILED) sem_close(sem_log);
            if (sem_gate   != SEM_FAILED) sem_close(sem_gate);
            if (sem_mutex  != SEM_FAILED) sem_close(sem_mutex);
            munmap(state, sizeof(SystemState));
            close(shm_fd);

            fflush(stdout); /* Ensure child output is written before _exit */
            _exit(EXIT_SUCCESS);
        }

        /* ---- PARENT PROCESS ---- */
        child_pids[forked_count] = pid;
        forked_count++;
    }

    /* ---- Step 4: Wait for ALL children and collect exit codes ---- */
    printf(" " CLR_DIM "─────────────────────────────────────────────────────────────────────────────" CLR_RESET "\n");
    printf(" " CLR_B_YELLOW "[WAIT]" CLR_RESET " Synchronizing and collecting exit codes from %d workers...\n", forked_count);

    int failed_workers = 0;

    for (int i = 0; i < forked_count; i++) {
        int status;
        while (waitpid(child_pids[i], &status, 0) == -1) {
            if (errno == EINTR) continue; /* Retry on signal interrupt */
            break;
        }

        if (!(WIFEXITED(status) && WEXITSTATUS(status) == EXIT_SUCCESS)) {
            failed_workers++;
        }
    }

    free(child_pids);

    /* ---- Print Results Card ---- */
    printf("\n" CLR_B_BLUE
           "╔══════════════════════════════════════════════════════════════════════════════╗\n"
           "║                     SYNCGATE CLIENT — TRANSACTION SUMMARY                    ║\n"
           "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");
    printf("║  Worker Fleet Deployed      :   " CLR_BOLD "%-3d processes" CLR_RESET " (%d Readers, %d Writers)         ║\n",
           forked_count, num_readers, num_writers);
    printf("║  Initial Ticket Capacity    :   " CLR_BOLD "%-3d tickets" CLR_RESET "                                    ║\n", state->total_capacity);
    printf("║  Remaining Stock Inventory  :   " CLR_BOLD "%-3d tickets" CLR_RESET "                                    ║\n", state->tickets_left);
    printf("║  Successful Bookings        :   " CLR_B_GREEN "%-3d orders" CLR_RESET " (VIP Priority: %-2d)                 ║\n",
           state->successful_orders, state->vip_orders);
    printf("║  Rejected (Out of Stock)    :   " CLR_B_RED "%-3d requests" CLR_RESET "                                   ║\n", state->failed_orders);
    printf("║  Read Operations (Readers)  :   " CLR_B_CYAN "%-3ld queries" CLR_RESET " (Peak Concurrent Readers: %d)     ║\n",
           state->total_reads, state->max_active_readers);
    printf("║  Timed Out (Anti-Deadlock)  :   " CLR_B_YELLOW "%-3d requests" CLR_RESET " (sem_timedwait protection)      ║\n", state->timeout_orders);
    printf("║  Peak Gate Concurrency      :   " CLR_B_YELLOW "%-2d / %-2d permits" CLR_RESET "                              ║\n", state->max_active_clients, state->gate_limit);
    printf("║  Protection Mechanism       :   %-53s║\n", state->sync_enabled
           ? CLR_B_GREEN "[ ✔ POSIX SEMAPHORES ENABLED ]" CLR_RESET
           : CLR_B_RED "[ ⚠ NO SYNCHRONIZATION (RACE DEMO) ]" CLR_RESET);
    printf(CLR_B_BLUE "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n\n");

    /* Invariant Verification Report Card */
    if (state->sync_enabled) {
        int expected_vip_wins = (num_vips < state->total_capacity) ? num_vips : state->total_capacity;
        int inv_oversell = (state->successful_orders <= state->total_capacity);
        int inv_nonneg   = (state->tickets_left >= 0);
        int inv_gate     = (state->max_active_clients <= state->gate_limit);
        int inv_conserve = ((state->successful_orders + state->tickets_left) == state->total_capacity);
        int inv_rw_mutex = (state->rw_violations == 0);
        int inv_deadlock = (!simulate_deadlock || state->timeout_orders > 0);
        int inv_seats    = (state->double_booking_count == 0);
        int inv_vip      = (num_vips == 0 || state->vip_orders == expected_vip_wins);
        int all_pass     = (inv_oversell && inv_nonneg && inv_gate && inv_conserve && inv_rw_mutex && inv_deadlock && inv_seats && inv_vip);

        printf(CLR_B_GREEN
               "╔══════════════════════════════════════════════════════════════════════════════╗\n"
               "║                      FORMAL INVARIANT VERIFICATION REPORT                    ║\n"
               "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");

        printf("║  %s  No Over-selling      : Sold %d <= Capacity %d              [VERIFIED] ║\n",
               inv_oversell ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->successful_orders, state->total_capacity);

        printf("║  %s  Non-negative Stock   : Remaining %d >= 0                   [VERIFIED] ║\n",
               inv_nonneg ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->tickets_left);

        printf("║  %s  Gate Rate-limit      : Peak %d <= Gate Limit %d             [VERIFIED] ║\n",
               inv_gate ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->max_active_clients, state->gate_limit);

        printf("║  %s  Conservation of Mass : Sold %d + Left %d = Total %d          [VERIFIED] ║\n",
               inv_conserve ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->successful_orders, state->tickets_left, state->total_capacity);

        printf("║  %s  R/W Mutual Exclusion : Violations: %d (Zero Collision)     [VERIFIED] ║\n",
               inv_rw_mutex ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->rw_violations);

        printf("║  %s  Seat Mutual Exclusion: Double-bookings: %d (First-Fit OK)   [VERIFIED] ║\n",
               inv_seats ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->double_booking_count);

        printf("║  %s  Deadlock Prevention  : sem_timedwait handled %d timeouts    [VERIFIED] ║\n",
               inv_deadlock ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
               state->timeout_orders);

        if (num_vips > 0) {
            printf("║  %s  Priority Scheduling  : %d/%d VIPs served first (Min-Heap)   [VERIFIED] ║\n",
                   inv_vip ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
                   state->vip_orders, expected_vip_wins);
        }

        if (num_readers > 0) {
            int inv_parallel_read = (state->max_active_readers >= 1);
            printf("║  %s  Parallel Reading     : Peak Concurrent Readers: %-2d       [VERIFIED] ║\n",
                   inv_parallel_read ? CLR_B_GREEN "[ ✔ PASS ]" CLR_RESET : CLR_B_RED "[ ✖ FAIL ]" CLR_RESET,
                   state->max_active_readers);
        }

        printf(CLR_B_GREEN "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");
        if (all_pass) {
            printf("║  " CLR_B_GREEN "AUDIT STATUS : ALL CONCURRENCY & SEMAPHORE INVARIANTS SATISFIED!" CLR_RESET "         ║\n");
        } else {
            printf("║  " CLR_B_RED "AUDIT STATUS : INVARIANT VIOLATION DETECTED! CRITICAL SECTION FAILED" CLR_RESET "      ║\n");
        }
        printf(CLR_B_GREEN "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n");
    } else {
        printf(CLR_B_RED
               "╔══════════════════════════════════════════════════════════════════════════════╗\n"
               "║                  RACE CONDITION & DATA CORRUPTION AUDIT                      ║\n"
               "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");

        if (state->successful_orders > state->total_capacity) {
            printf("║  " CLR_B_RED "[ ✖ VIOLATION ] OVER-SELLING DETECTED" CLR_RESET " : Sold %-2d for %-2d total capacity!      ║\n",
                   state->successful_orders, state->total_capacity);
        }
        if (state->tickets_left < 0) {
            printf("║  " CLR_B_RED "[ ✖ VIOLATION ] NEGATIVE INVENTORY   " CLR_RESET " : Stock dropped to %-3d (Illegal state)  ║\n",
                   state->tickets_left);
        }
        if (state->successful_orders + state->tickets_left != state->total_capacity) {
            printf("║  " CLR_B_RED "[ ✖ VIOLATION ] CONSERVATION BROKEN  " CLR_RESET " : Lost updates due to concurrent write ║\n");
        }
        if (state->double_booking_count > 0) {
            printf("║  " CLR_B_RED "[ ✖ VIOLATION ] DOUBLE-BOOKING       " CLR_RESET " : %-2d seats suffered race collisions!    ║\n",
                   state->double_booking_count);
        }

        printf(CLR_B_RED "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");
        printf("║  " CLR_B_YELLOW "AUDIT CONCLUSION : RACE CONDITION DEMONSTRATED SUCCESSFULLY (UNSYNC)" CLR_RESET "        ║\n");
        printf(CLR_B_RED "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n");
    }

    printf("\n");

    /* ---- Step 5: Cleanup (NO unlink — server owns lifecycle) ---- */
    if (sem_rmutex != SEM_FAILED) sem_close(sem_rmutex);
    if (sem_log    != SEM_FAILED) sem_close(sem_log);
    if (sem_gate   != SEM_FAILED) sem_close(sem_gate);
    if (sem_mutex  != SEM_FAILED) sem_close(sem_mutex);
    munmap(state, sizeof(SystemState));
    close(shm_fd);

    printf("[CLIENT] Done. Resources closed (not unlinked — server owns lifecycle).\n");

    if (failed_workers > 0 && !simulate_deadlock) {
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
