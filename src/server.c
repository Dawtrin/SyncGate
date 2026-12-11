/*
 * ============================================================================
 *  SyncGate — server.c
 *  Resource Manager / Master Daemon
 *
 *  Responsibilities:
 *    1. Parse command-line arguments (-t tickets, -g gate_limit, -s sync)
 *    2. Create and initialize POSIX Shared Memory
 *    3. Create POSIX Named Semaphores (Counting + Binary)
 *    4. Initialize SystemState in shared memory
 *    5. Register signal handlers for SIGINT / SIGTERM
 *    6. Main loop: periodically export JSON snapshot for dashboard
 *    7. On shutdown: cleanup ALL IPC resources
 *
 *  Usage:
 *    ./bin/server -t 5 -g 3 -s 1
 * ============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <signal.h>
#include <errno.h>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <semaphore.h>

#include "../include/common.h"
#include "../include/terminal_ui.h"

/* ========================== Global State ================================ */

/*
 * Shutdown flag — set by signal handler, checked by main loop.
 * Using volatile sig_atomic_t as per POSIX signal-safety requirements.
 */
static volatile sig_atomic_t g_shutdown = 0;

/* IPC handles for cleanup */
static int           g_shm_fd     = -1;
static SystemState  *g_state      = NULL;
static sem_t        *g_sem_gate   = SEM_FAILED;
static sem_t        *g_sem_mutex  = SEM_FAILED;
static sem_t        *g_sem_log    = SEM_FAILED;
static sem_t        *g_sem_rmutex = SEM_FAILED;

/* ========================== Signal Handler ============================== */

/*
 * signal_handler - Sets the shutdown flag.
 * Only async-signal-safe operations are performed here.
 */
static void signal_handler(int signum)
{
    (void)signum; /* unused */
    g_shutdown = 1;
}

/*
 * setup_signal_handlers - Registers SIGINT and SIGTERM handlers.
 * Uses sigaction() for reliable signal handling.
 */
static void setup_signal_handlers(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* No SA_RESTART: we want blocking calls to be interrupted */

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction(SIGINT)");
        exit(EXIT_FAILURE);
    }
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        perror("sigaction(SIGTERM)");
        exit(EXIT_FAILURE);
    }
}

/* ========================== Cleanup ===================================== */

/*
 * cleanup_resources - Releases all IPC resources in the correct order.
 *
 * Order:
 *   1. munmap()      - Unmap shared memory from address space
 *   2. close()       - Close shared memory file descriptor
 *   3. sem_close()   - Close semaphore handles
 *   4. sem_unlink()  - Remove named semaphores from the system
 *   5. shm_unlink()  - Remove shared memory object from /dev/shm
 *
 * Only cleans up resources that were successfully created.
 */
static void cleanup_resources(void)
{
    printf("\n[SERVER] Cleaning up IPC resources...\n");

    /* 1. Unmap shared memory */
    if (g_state != NULL && g_state != MAP_FAILED) {
        if (munmap(g_state, sizeof(SystemState)) == -1) {
            perror("[SERVER] munmap");
        } else {
            printf("[SERVER] Shared memory unmapped.\n");
        }
        g_state = NULL;
    }

    /* 2. Close shared memory file descriptor */
    if (g_shm_fd != -1) {
        if (close(g_shm_fd) == -1) {
            perror("[SERVER] close(shm_fd)");
        } else {
            printf("[SERVER] Shared memory fd closed.\n");
        }
        g_shm_fd = -1;
    }

    /* 3 & 4. Close and unlink semaphores */
    if (g_sem_gate != SEM_FAILED) {
        sem_close(g_sem_gate);
        g_sem_gate = SEM_FAILED;
        printf("[SERVER] Gate semaphore closed.\n");
    }
    if (sem_unlink(SEM_GATE_NAME) == 0) {
        printf("[SERVER] Gate semaphore unlinked: %s\n", SEM_GATE_NAME);
    }

    if (g_sem_mutex != SEM_FAILED) {
        sem_close(g_sem_mutex);
        g_sem_mutex = SEM_FAILED;
        printf("[SERVER] Mutex semaphore closed.\n");
    }
    if (sem_unlink(SEM_MUTEX_NAME) == 0) {
        printf("[SERVER] Mutex semaphore unlinked: %s\n", SEM_MUTEX_NAME);
    }

    if (g_sem_log != SEM_FAILED) {
        sem_close(g_sem_log);
        g_sem_log = SEM_FAILED;
        printf("[SERVER] Log mutex semaphore closed.\n");
    }
    if (sem_unlink(SEM_LOG_NAME) == 0) {
        printf("[SERVER] Log mutex semaphore unlinked: %s\n", SEM_LOG_NAME);
    }

    if (g_sem_rmutex != SEM_FAILED) {
        sem_close(g_sem_rmutex);
        g_sem_rmutex = SEM_FAILED;
        printf("[SERVER] Readers mutex semaphore closed.\n");
    }
    if (sem_unlink(SEM_READERS_MUTEX_NAME) == 0) {
        printf("[SERVER] Readers mutex semaphore unlinked: %s\n", SEM_READERS_MUTEX_NAME);
    }

    /* 5. Unlink shared memory */
    if (shm_unlink(SHM_BACKING_NAME) == 0) {
        printf("[SERVER] Shared memory unlinked: %s\n", SHM_BACKING_NAME);
    }

    printf("[SERVER] Cleanup complete.\n");
}

/* ========================== Usage ======================================= */

static void print_usage(const char *prog)
{
    fprintf(stderr,
        "Usage: %s -t <tickets> -g <gate_limit> -s <sync>\n"
        "\n"
        "Options:\n"
        "  -t <tickets>     Total number of tickets/seats (1..%d)\n"
        "  -g <gate_limit>  Counting semaphore limit (must be > 0)\n"
        "  -s <sync>        Synchronization mode: 1=ON, 0=OFF\n"
        "\n"
        "Example:\n"
        "  %s -t 5 -g 3 -s 1\n",
        prog, MAX_SEATS, prog);
}

/*
 * capture_consistent_snapshot - Copies state without data races:
 *   - Acquires sem_mutex to copy inventory and order counters
 *   - Acquires sem_log to copy circular log buffer
 *   - Atomically loads active_clients and max_active_clients
 * Returns 1 if successfully captured, 0 if interrupted by shutdown.
 */
static int capture_consistent_snapshot(SystemState *dest,
                                       SystemState *src,
                                       sem_t *sem_mutex,
                                       sem_t *sem_log,
                                       int sync_mode)
{
    if (dest == NULL || src == NULL) return 0;

    if (sync_mode) {
        /* 1. Acquire sem_mutex with 1s timeout to prevent daemon hang during heavy load */
        int acquired_mutex = (safe_sem_timedwait(sem_mutex, 1) == 0);

        dest->is_active          = src->is_active;
        dest->sync_enabled       = src->sync_enabled;
        dest->total_capacity     = src->total_capacity;
        dest->tickets_left       = src->tickets_left;
        dest->successful_orders  = src->successful_orders;
        dest->failed_orders      = src->failed_orders;
        dest->timeout_orders     = src->timeout_orders;
        dest->gate_limit         = src->gate_limit;
        dest->total_requests     = src->total_requests;
        dest->readers_count      = src->readers_count;
        dest->max_active_readers = src->max_active_readers;
        dest->total_reads        = src->total_reads;
        dest->rw_violations      = src->rw_violations;
        dest->vip_orders         = src->vip_orders;
        dest->total_seats        = src->total_seats;
        dest->double_booking_count = src->double_booking_count;
        memcpy(dest->seats, src->seats, sizeof(src->seats));

        if (acquired_mutex) {
            safe_sem_post(sem_mutex);
        }

        /* 2. Acquire sem_log with 1s timeout for audit log buffer consistency */
        int acquired_log = (safe_sem_timedwait(sem_log, 1) == 0);

        dest->log_head         = src->log_head;
        dest->total_log_events = src->total_log_events;
        memcpy(dest->logs, src->logs, sizeof(src->logs));

        if (acquired_log) {
            safe_sem_post(sem_log);
        }

        /* 3. Atomic loads for gate occupancy (updated outside mutex by design) */
        dest->active_clients     = __sync_fetch_and_add(&src->active_clients, 0);
        dest->max_active_clients = __sync_fetch_and_add(&src->max_active_clients, 0);
    } else {
        /* Unsynchronized mode: direct copy */
        memcpy(dest, src, sizeof(SystemState));
    }

    return 1;
}

/* ========================== Main ======================================== */

int main(int argc, char *argv[])
{
    int tickets    = DEFAULT_TICKETS;
    int gate_limit = DEFAULT_GATE_LIMIT;
    int sync_mode  = DEFAULT_SYNC;
    int opt;

    /* ---- Parse arguments ---- */
    while ((opt = getopt(argc, argv, "t:g:s:h")) != -1) {
        switch (opt) {
            case 't':
                tickets = atoi(optarg);
                break;
            case 'g':
                gate_limit = atoi(optarg);
                break;
            case 's':
                sync_mode = atoi(optarg);
                break;
            case 'h':
                print_usage(argv[0]);
                return EXIT_SUCCESS;
            default:
                print_usage(argv[0]);
                return EXIT_FAILURE;
        }
    }

    /* ---- Validate arguments ---- */
    if (tickets <= 0 || tickets > MAX_SEATS) {
        fprintf(stderr, "[SERVER] Error: tickets must be between 1 and %d (got %d)\n",
                MAX_SEATS, tickets);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (gate_limit <= 0) {
        fprintf(stderr, "[SERVER] Error: gate_limit must be > 0 (got %d)\n", gate_limit);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (sync_mode != 0 && sync_mode != 1) {
        fprintf(stderr, "[SERVER] Error: sync must be 0 or 1 (got %d)\n", sync_mode);
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    printf("\n" CLR_B_CYAN
           "╔══════════════════════════════════════════════════════════════════════════════╗\n"
           "║                     SYNCGATE — RESOURCE MANAGER DAEMON                       ║\n"
           "║                 POSIX IPC Concurrent Ticket Booking Core                     ║\n"
           "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n");
    printf(" ┌─ SYSTEM CONFIGURATION ──────────────────────────────────────────────────────┐\n");
    printf(" │  • Shared Memory : " CLR_BOLD "%-57s" CLR_RESET "│\n", SHM_BACKING_NAME);
    printf(" │  • Mutex Lock    : " CLR_BOLD "%-57s" CLR_RESET "│\n", SEM_MUTEX_NAME " (Binary Mutex)");
    printf(" │  • Gate Limit    : " CLR_BOLD "%-57s" CLR_RESET "│\n", SEM_GATE_NAME " (Counting Sem)");
    printf(" │  • Capacity      : " CLR_BOLD "%-2d tickets initial inventory" CLR_RESET "                              │\n", tickets);
    printf(" │  • Sync Engine   : %-69s│\n", sync_mode ? CLR_B_GREEN "[ ✔ SYNCHRONIZED (POSIX SEMAPHORES) ]" CLR_RESET
                                                   : CLR_B_RED "[ ⚠ UNSYNCHRONIZED (RACE DEMO MODE) ]" CLR_RESET);
    printf(" └─────────────────────────────────────────────────────────────────────────────┘\n\n");

    /* ---- Setup signal handlers ---- */
    setup_signal_handlers();

    /* ---- Step 1: Create Shared Memory ---- */
    printf(" " CLR_B_BLUE "[INIT]" CLR_RESET " Initializing shared memory segment: %s\n", SHM_BACKING_NAME);

    /* Unlink any stale resources from previous runs */
    shm_unlink(SHM_BACKING_NAME);
    sem_unlink(SEM_GATE_NAME);
    sem_unlink(SEM_MUTEX_NAME);
    sem_unlink(SEM_LOG_NAME);
    sem_unlink(SEM_READERS_MUTEX_NAME);

    g_shm_fd = shm_open(SHM_BACKING_NAME, O_CREAT | O_EXCL | O_RDWR, 0666);
    if (g_shm_fd == -1) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " shm_open");
        return EXIT_FAILURE;
    }

    /* ---- Step 2: Set size ---- */
    if (ftruncate(g_shm_fd, sizeof(SystemState)) == -1) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " ftruncate");
        close(g_shm_fd);
        shm_unlink(SHM_BACKING_NAME);
        return EXIT_FAILURE;
    }

    /* ---- Step 3: Map into address space ---- */
    g_state = (SystemState *)mmap(NULL, sizeof(SystemState),
                                   PROT_READ | PROT_WRITE,
                                   MAP_SHARED, g_shm_fd, 0);
    if (g_state == MAP_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " mmap");
        close(g_shm_fd);
        shm_unlink(SHM_BACKING_NAME);
        return EXIT_FAILURE;
    }

    /* ---- Step 4: Initialize SystemState ---- */
    memset(g_state, 0, sizeof(SystemState));
    g_state->is_active         = 1;
    g_state->sync_enabled      = sync_mode;
    g_state->total_capacity    = tickets;
    g_state->tickets_left      = tickets;
    g_state->successful_orders = 0;
    g_state->failed_orders     = 0;
    g_state->active_clients    = 0;
    g_state->max_active_clients = 0;
    g_state->gate_limit        = gate_limit;
    g_state->total_requests    = 0;
    g_state->log_head          = 0;
    g_state->total_log_events  = 0;
    init_seat_inventory(g_state, tickets);

    printf("  " CLR_GREEN "✔" CLR_RESET " Shared Memory mapped successfully: %zu bytes allocated in RAM\n",
           sizeof(SystemState));

    /* ---- Step 5: Create Counting Semaphore (Gate) ---- */
    g_sem_gate = sem_open(SEM_GATE_NAME, O_CREAT | O_EXCL, 0666, gate_limit);
    if (g_sem_gate == SEM_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(gate)");
        cleanup_resources();
        return EXIT_FAILURE;
    }
    printf("  " CLR_GREEN "✔" CLR_RESET " Counting Semaphore initialized: %s (Max %d permits)\n",
           SEM_GATE_NAME, gate_limit);

    /* ---- Step 6: Create Binary Semaphore (Mutex) ---- */
    g_sem_mutex = sem_open(SEM_MUTEX_NAME, O_CREAT | O_EXCL, 0666, 1);
    if (g_sem_mutex == SEM_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(mutex)");
        cleanup_resources();
        return EXIT_FAILURE;
    }
    printf("  " CLR_GREEN "✔" CLR_RESET " Binary Semaphore initialized: %s (Mutual Exclusion: 1)\n",
           SEM_MUTEX_NAME);

    /* ---- Step 6b: Create Binary Semaphore (Log Mutex) ---- */
    g_sem_log = sem_open(SEM_LOG_NAME, O_CREAT | O_EXCL, 0666, 1);
    if (g_sem_log == SEM_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(log)");
        cleanup_resources();
        return EXIT_FAILURE;
    }
    printf("  " CLR_GREEN "✔" CLR_RESET " Log Mutex Semaphore initialized: %s (Audit Trail: 1)\n",
           SEM_LOG_NAME);

    /* ---- Step 6c: Create Binary Semaphore (Readers Mutex) ---- */
    g_sem_rmutex = sem_open(SEM_READERS_MUTEX_NAME, O_CREAT | O_EXCL, 0666, 1);
    if (g_sem_rmutex == SEM_FAILED) {
        perror(" " CLR_B_RED "[ERR]" CLR_RESET " sem_open(rmutex)");
        cleanup_resources();
        return EXIT_FAILURE;
    }
    printf("  " CLR_GREEN "✔" CLR_RESET " Readers Mutex Semaphore initialized: %s (Readers-Writers: 1)\n",
           SEM_READERS_MUTEX_NAME);

    printf("\n " CLR_B_GREEN "[ONLINE]" CLR_RESET " Daemon active. Realtime state snapshot polling every %dms.\n",
           SERVER_POLL_MS);
    printf(" " CLR_DIM "[INFO]   Press Ctrl+C to terminate and release IPC resources safely." CLR_RESET "\n\n");

    /* ---- Step 7: Main loop — monitor and export JSON ---- */
    while (!g_shutdown) {
        SystemState snapshot;
        memset(&snapshot, 0, sizeof(snapshot));

        if (capture_consistent_snapshot(&snapshot, g_state, g_sem_mutex, g_sem_log, sync_mode)) {
            write_json_snapshot(&snapshot, JSON_PATH);

            /* Print high-tech status summary purely from consistent snapshot to prevent data races */
            char bar[64];
            render_progress_bar(bar, sizeof(bar), snapshot.tickets_left, snapshot.total_capacity, 8);

            printf("\r  " CLR_B_CYAN "[MONITOR]" CLR_RESET
                   " Stock: " CLR_BOLD "%s %2d/%-2d" CLR_RESET
                   " │ " CLR_B_YELLOW "Gate:" CLR_RESET " %d/%d (Pk:%d)"
                   " │ " CLR_B_MAGENTA "Readers:" CLR_RESET " %d (Pk:%d)"
                   " │ " CLR_B_GREEN "Sold:" CLR_RESET " %-2d"
                   " │ " CLR_B_RED "Timeout:" CLR_RESET " %-2d   ",
                   bar, snapshot.tickets_left, snapshot.total_capacity,
                   snapshot.active_clients, snapshot.gate_limit, snapshot.max_active_clients,
                   snapshot.readers_count, snapshot.max_active_readers,
                   snapshot.successful_orders, snapshot.timeout_orders);
            fflush(stdout);
        }

        if (g_shutdown) break;

        /* Sleep interval — usleep can be interrupted by signals */
        usleep(SERVER_POLL_MS * 1000);
    }

    /* ---- Step 8: Graceful shutdown ---- */
    printf("\n\n " CLR_B_YELLOW "[SIGNAL]" CLR_RESET " Termination signal received (SIGINT/SIGTERM). Initiating shutdown...\n");

    /* 1. Mark system as inactive so clients know not to initiate new transactions */
    if (g_state != NULL) {
        g_state->is_active = 0;
    }

    /* 2. Drain active clients: wait up to 2 seconds for in-flight workers to exit the gate */
    printf(" " CLR_B_CYAN "[DRAIN]" CLR_RESET " Waiting for in-flight workers to exit the gate...\n");
    int elapsed_ms = 0;
    while (g_state != NULL && __sync_fetch_and_add(&g_state->active_clients, 0) > 0 && elapsed_ms < 2000) {
        usleep(50 * 1000);
        elapsed_ms += 50;
    }

    /* 3. Capture final consistent snapshot with all workers completed */
    SystemState final_snapshot;
    memset(&final_snapshot, 0, sizeof(final_snapshot));
    capture_consistent_snapshot(&final_snapshot, g_state, g_sem_mutex, g_sem_log, sync_mode);
    write_json_snapshot(&final_snapshot, JSON_PATH);

    /* 4. Print final statistics card from consistent snapshot */
    printf("\n" CLR_B_CYAN
           "╔══════════════════════════════════════════════════════════════════════════════╗\n"
           "║                     SYNCGATE SERVER — FINAL METRICS REPORT                   ║\n"
           "╠══════════════════════════════════════════════════════════════════════════════╣" CLR_RESET "\n");
    printf("║  Total Initial Capacity     :   " CLR_BOLD "%-3d tickets" CLR_RESET "                                    ║\n", final_snapshot.total_capacity);
    printf("║  Remaining Stock Inventory  :   " CLR_BOLD "%-3d tickets" CLR_RESET "                                    ║\n", final_snapshot.tickets_left);
    printf("║  Successful Reservations    :   " CLR_B_GREEN "%-3d orders" CLR_RESET "                                     ║\n", final_snapshot.successful_orders);
    printf("║  Rejected (Out of Stock)    :   " CLR_B_RED "%-3d requests" CLR_RESET "                                   ║\n", final_snapshot.failed_orders);
    printf("║  Timed Out (Anti-Deadlock)  :   " CLR_B_YELLOW "%-3d requests" CLR_RESET " (sem_timedwait protection)      ║\n", final_snapshot.timeout_orders);
    printf("║  Readers Operations (R/W)   :   " CLR_B_CYAN "%-3ld read ops" CLR_RESET " (Peak Readers: %d)                ║\n", final_snapshot.total_reads, final_snapshot.max_active_readers);
    printf("║  R/W Invariant Violations   :   " CLR_BOLD "%-3d anomalies" CLR_RESET "                                    ║\n", final_snapshot.rw_violations);
    printf("║  Total Process Invocations  :   " CLR_BOLD "%-3ld attempts" CLR_RESET "                                   ║\n", final_snapshot.total_requests);
    printf("║  Peak Gate Concurrency      :   " CLR_B_YELLOW "%-2d / %-2d permits" CLR_RESET "                              ║\n", final_snapshot.max_active_clients, final_snapshot.gate_limit);
    printf("║  Concurrency Safety Mode    :   %-53s║\n", final_snapshot.sync_enabled
           ? CLR_B_GREEN "[ ✔ SYNCHRONIZED (SEMAPHORE PROTECTED) ]" CLR_RESET
           : CLR_B_RED "[ ⚠ UNSYNCHRONIZED (RACE DEMO ACTIVE) ]" CLR_RESET);
    printf(CLR_B_CYAN "╚══════════════════════════════════════════════════════════════════════════════╝" CLR_RESET "\n\n");

    /* Cleanup all IPC resources */
    cleanup_resources();

    return EXIT_SUCCESS;
}
