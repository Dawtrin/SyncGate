/*
 * ============================================================================
 *  SyncGate — utils.c
 *  Utility functions shared between server and client.
 *
 *  Provides:
 *    - Microsecond timestamp
 *    - Circular log buffer writer
 *    - JSON snapshot exporter
 *    - Timestamp formatter
 * ============================================================================
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <errno.h>

#include "../include/common.h"

/* ------------------------------------------------------------------------ */
/*  get_timestamp_us                                                        */
/* ------------------------------------------------------------------------ */

long long get_timestamp_us(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000000LL + (long long)tv.tv_usec;
}

/* ------------------------------------------------------------------------ */
/*  log_event                                                               */
/*                                                                          */
/*  Writes a single LogEvent into the circular buffer at position           */
/*  state->log_head, then advances log_head with wrap-around.               */
/*                                                                          */
/*  MUST be called inside the Binary Semaphore critical section when        */
/*  sync_enabled = 1.                                                       */
/* ------------------------------------------------------------------------ */

void log_event(SystemState *state, pid_t pid, const char *action)
{
    if (state == NULL || action == NULL) {
        return;
    }

    int idx = state->log_head;

    state->logs[idx].timestamp        = get_timestamp_us();
    state->logs[idx].pid              = pid;
    state->logs[idx].remaining_tickets = state->tickets_left;

    /* Safe string copy for action */
    strncpy(state->logs[idx].action, action, sizeof(state->logs[idx].action) - 1);
    state->logs[idx].action[sizeof(state->logs[idx].action) - 1] = '\0';

    /* Advance circular buffer head */
    state->log_head = (idx + 1) % LOG_BUFFER_SIZE;
    state->total_log_events++;
}

/* ------------------------------------------------------------------------ */
/*  Priority Queue (Min-Heap) Implementation                                 */
/*  Operates strictly on bounded array in Shared Memory (Zero-Pointer)       */
/* ------------------------------------------------------------------------ */

void pq_init(PriorityQueue *pq)
{
    if (pq == NULL) return;
    pq->size = 0;
    memset(pq->heap, 0, sizeof(pq->heap));
}

/* Compare two requests: returns < 0 if a should come before b */
static int compare_requests(const BookingRequest *a, const BookingRequest *b)
{
    /* Higher priority (smaller integer value) comes first */
    if (a->priority != b->priority) {
        return a->priority - b->priority;
    }
    /* FIFO arrival tie-breaker */
    if (a->arrival_us < b->arrival_us) return -1;
    if (a->arrival_us > b->arrival_us) return 1;
    return 0;
}

int pq_push(PriorityQueue *pq, pid_t pid, int priority, long long arrival_us)
{
    if (pq == NULL || pq->size >= MAX_CLIENTS) {
        return -1; /* Queue full */
    }

    int i = pq->size++;
    pq->heap[i].pid = pid;
    pq->heap[i].priority = priority;
    pq->heap[i].arrival_us = arrival_us;

    /* Sift up */
    while (i > 0) {
        int parent = (i - 1) / 2;
        if (compare_requests(&pq->heap[i], &pq->heap[parent]) < 0) {
            BookingRequest temp = pq->heap[i];
            pq->heap[i] = pq->heap[parent];
            pq->heap[parent] = temp;
            i = parent;
        } else {
            break;
        }
    }
    return 0;
}

int pq_pop(PriorityQueue *pq, BookingRequest *out)
{
    if (pq == NULL || pq->size <= 0) {
        return -1; /* Queue empty */
    }

    if (out != NULL) {
        *out = pq->heap[0];
    }

    pq->size--;
    if (pq->size > 0) {
        pq->heap[0] = pq->heap[pq->size];

        /* Sift down */
        int i = 0;
        while (1) {
            int left = 2 * i + 1;
            int right = 2 * i + 2;
            int smallest = i;

            if (left < pq->size && compare_requests(&pq->heap[left], &pq->heap[smallest]) < 0) {
                smallest = left;
            }
            if (right < pq->size && compare_requests(&pq->heap[right], &pq->heap[smallest]) < 0) {
                smallest = right;
            }

            if (smallest != i) {
                BookingRequest temp = pq->heap[i];
                pq->heap[i] = pq->heap[smallest];
                pq->heap[smallest] = temp;
                i = smallest;
            } else {
                break;
            }
        }
    }
    return 0;
}

int pq_peek(const PriorityQueue *pq, BookingRequest *out)
{
    if (pq == NULL || pq->size <= 0 || out == NULL) {
        return -1;
    }
    *out = pq->heap[0];
    return 0;
}

/* ------------------------------------------------------------------------ */
/*  Explicit Seat Inventory Management                                      */
/* ------------------------------------------------------------------------ */

void init_seat_inventory(SystemState *state, int total_seats)
{
    if (state == NULL) return;
    if (total_seats > MAX_SEATS) total_seats = MAX_SEATS;
    if (total_seats <= 0) total_seats = DEFAULT_TICKETS;

    state->total_seats = total_seats;
    state->double_booking_count = 0;
    state->vip_orders = 0;
    pq_init(&state->pqueue);

    for (int i = 0; i < MAX_SEATS; i++) {
        state->seats[i].seat_id = i + 1;
        snprintf(state->seats[i].seat_code, sizeof(state->seats[i].seat_code), "A%d", i + 1);
        state->seats[i].status = (i < total_seats) ? SEAT_FREE : SEAT_BOOKED;
        state->seats[i].owner_pid = 0;
        state->seats[i].is_vip = 0;
        state->seats[i].booked_at_us = 0;
        state->seats[i].collision_count = 0;
    }
}

/*
 * allocate_seat_synchronized — First-Fit search within critical section.
 * Guarantees no two processes acquire the same seat.
 */
int allocate_seat_synchronized(SystemState *state, pid_t pid, int is_vip, Seat *out_seat)
{
    if (state == NULL) return -1;

    for (int i = 0; i < state->total_seats; i++) {
        if (state->seats[i].status == SEAT_FREE) {
            state->seats[i].status = SEAT_BOOKED;
            state->seats[i].owner_pid = pid;
            state->seats[i].is_vip = is_vip;
            state->seats[i].booked_at_us = get_timestamp_us();
            if (is_vip) {
                state->vip_orders++;
            }
            if (out_seat != NULL) {
                *out_seat = state->seats[i];
            }
            return i; /* Index of allocated seat */
        }
    }
    return -1; /* Out of stock */
}

/*
 * allocate_seat_unsynchronized — Intentionally races during inventory allocation.
 * If multiple clients select the same seat slot, records SEAT_COLLIDED.
 */
int allocate_seat_unsynchronized(SystemState *state, pid_t pid, Seat *out_seat)
{
    if (state == NULL) return -1;

    /* 1. Read first available seat */
    int target_idx = -1;
    for (int i = 0; i < state->total_seats; i++) {
        if (state->seats[i].status == SEAT_FREE) {
            target_idx = i;
            break;
        }
    }

    /* Artificial race delay */
    usleep(RACE_DELAY_US);

    /* 2. Write to target seat without lock protection */
    if (target_idx != -1) {
        if (state->seats[target_idx].status != SEAT_FREE) {
            /* Collision / Double Booking Detected! */
            state->seats[target_idx].status = SEAT_COLLIDED;
            state->seats[target_idx].collision_count++;
            state->double_booking_count++;
        } else {
            state->seats[target_idx].status = SEAT_BOOKED;
            state->seats[target_idx].owner_pid = pid;
            state->seats[target_idx].booked_at_us = get_timestamp_us();
        }

        if (out_seat != NULL) {
            *out_seat = state->seats[target_idx];
        }
        return target_idx;
    }
    return -1;
}

/* ------------------------------------------------------------------------ */
/*  format_timestamp                                                        */
/*                                                                          */
/*  Converts microsecond timestamp to "HH:MM:SS.uuuuuu" format.            */
/* ------------------------------------------------------------------------ */

void format_timestamp(long long timestamp_us, char *buf, size_t buf_size)
{
    if (buf == NULL || buf_size == 0) {
        return;
    }

    time_t secs = (time_t)(timestamp_us / 1000000LL);
    int    usec = (int)(timestamp_us % 1000000LL);

    struct tm tm_info;
    localtime_r(&secs, &tm_info);

    snprintf(buf, buf_size, "%02d:%02d:%02d.%06d",
             tm_info.tm_hour,
             tm_info.tm_min,
             tm_info.tm_sec,
             usec);
}

/* ------------------------------------------------------------------------ */
/*  ensure_directory                                                        */
/*                                                                          */
/*  Creates a directory if it does not already exist.                        */
/* ------------------------------------------------------------------------ */

static void ensure_directory(const char *path)
{
    struct stat st;
    if (stat(path, &st) == -1) {
        if (mkdir(path, 0755) == -1 && errno != EEXIST) {
            perror("ensure_directory: mkdir");
        }
    }
}

/* ------------------------------------------------------------------------ */
/*  write_json_snapshot                                                      */
/*                                                                          */
/*  Exports the current SystemState and recent log entries to a JSON file.  */
/*  The server calls this periodically so the web dashboard can poll it.    */
/*                                                                          */
/*  Output is written atomically: write to .tmp, then rename.               */
/* ------------------------------------------------------------------------ */

void write_json_snapshot(const SystemState *state, const char *filepath)
{
    if (state == NULL || filepath == NULL) {
        return;
    }

    /* Ensure runtime/ directory exists */
    ensure_directory("runtime");

    /* Write to temporary file first, then rename for atomicity */
    char tmp_path[256];
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", filepath);

    FILE *fp = fopen(tmp_path, "w");
    if (fp == NULL) {
        perror("write_json_snapshot: fopen");
        return;
    }

    /* --- System State --- */
    fprintf(fp, "{\n");
    fprintf(fp, "  \"is_active\": %s,\n",          state->is_active ? "true" : "false");
    fprintf(fp, "  \"sync_enabled\": %s,\n",       state->sync_enabled ? "true" : "false");
    fprintf(fp, "  \"total_capacity\": %d,\n",      state->total_capacity);
    fprintf(fp, "  \"tickets_left\": %d,\n",        state->tickets_left);
    fprintf(fp, "  \"successful_orders\": %d,\n",   state->successful_orders);
    fprintf(fp, "  \"failed_orders\": %d,\n",       state->failed_orders);
    fprintf(fp, "  \"timeout_orders\": %d,\n",      state->timeout_orders);
    fprintf(fp, "  \"active_clients\": %d,\n",      state->active_clients);
    fprintf(fp, "  \"max_active_clients\": %d,\n",  state->max_active_clients);
    fprintf(fp, "  \"gate_limit\": %d,\n",          state->gate_limit);
    fprintf(fp, "  \"readers_count\": %d,\n",       state->readers_count);
    fprintf(fp, "  \"max_active_readers\": %d,\n",   state->max_active_readers);
    fprintf(fp, "  \"total_reads\": %ld,\n",         state->total_reads);
    fprintf(fp, "  \"rw_violations\": %d,\n",       state->rw_violations);
    fprintf(fp, "  \"vip_orders\": %d,\n",          state->vip_orders);
    fprintf(fp, "  \"total_seats\": %d,\n",         state->total_seats);
    fprintf(fp, "  \"double_booking_count\": %d,\n", state->double_booking_count);
    fprintf(fp, "  \"total_requests\": %ld,\n",     state->total_requests);
    fprintf(fp, "  \"total_log_events\": %ld,\n",   state->total_log_events);

    /* --- Physical Seating Inventory Array --- */
    fprintf(fp, "  \"seats\": [\n");
    int seat_count = state->total_seats > 0 ? state->total_seats : state->total_capacity;
    if (seat_count > MAX_SEATS) seat_count = MAX_SEATS;
    for (int i = 0; i < seat_count; i++) {
        const Seat *s = &state->seats[i];
        const char *status_str = "FREE";
        if (s->status == SEAT_BOOKED) status_str = "BOOKED";
        else if (s->status == SEAT_COLLIDED) status_str = "COLLIDED";
        else if (s->status == SEAT_HELD) status_str = "HELD";

        fprintf(fp, "    {\"seat_id\": %d, \"code\": \"%s\", \"status\": \"%s\", \"owner_pid\": %ld, \"is_vip\": %s, \"collisions\": %d}%s\n",
                s->seat_id > 0 ? s->seat_id : i + 1,
                s->seat_code[0] ? s->seat_code : "A",
                status_str,
                (long)s->owner_pid,
                s->is_vip ? "true" : "false",
                s->collision_count,
                (i < seat_count - 1) ? "," : "");
    }
    fprintf(fp, "  ],\n");

    /* --- Recent Log Entries --- */
    fprintf(fp, "  \"logs\": [\n");

    /*
     * Use total_log_events (not total_requests) because each request
     * generates multiple log events (ENTER_GATE, ACQUIRE_LOCK, etc.).
     * With 30 clients and ~5 events each, total_log_events ≈ 150 while
     * total_requests = 30. Using total_requests would only show 30 of
     * the 100 buffer slots and always start from index 0.
     */
    int total_logged = (state->total_log_events < LOG_BUFFER_SIZE)
                       ? (int)state->total_log_events
                       : LOG_BUFFER_SIZE;
    if (total_logged < 0) total_logged = 0;

    int start;
    if (state->total_log_events <= LOG_BUFFER_SIZE) {
        start = 0;
    } else {
        start = state->log_head; /* oldest entry after wrap */
    }
    /* Defensive guard: ensure start is strictly within buffer bounds even if
     * memory was corrupted by race conditions during unsync mode */
    if (start < 0 || start >= LOG_BUFFER_SIZE) {
        start = 0;
    }

    char time_buf[32];
    for (int i = 0; i < total_logged; i++) {
        int idx = (start + i) % LOG_BUFFER_SIZE;
        const LogEvent *evt = &state->logs[idx];

        format_timestamp(evt->timestamp, time_buf, sizeof(time_buf));

        fprintf(fp, "    {");
        fprintf(fp, "\"timestamp\": \"%s\", ", time_buf);
        fprintf(fp, "\"timestamp_us\": %lld, ", evt->timestamp);
        fprintf(fp, "\"pid\": %ld, ", (long)evt->pid);
        fprintf(fp, "\"action\": \"%s\", ", evt->action);
        fprintf(fp, "\"remaining_tickets\": %d", evt->remaining_tickets);
        fprintf(fp, "}%s\n", (i < total_logged - 1) ? "," : "");
    }

    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");

    if (fclose(fp) != 0) {
        perror("write_json_snapshot: fclose");
        unlink(tmp_path);
        return;
    }

    /* Atomic rename */
    if (rename(tmp_path, filepath) != 0) {
        perror("write_json_snapshot: rename");
        unlink(tmp_path);
    }
}
