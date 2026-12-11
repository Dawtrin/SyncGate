#!/bin/bash
# ============================================================================
#  SyncGate — run_vip_demo.sh
#  Demo script: Shared Memory Min-Heap Priority Queue (VIP Scheduling)
#
#  Demonstrates:
#    - 8 seats (A1..A8), 20 concurrent booking processes (15 Regular + 5 VIP)
#    - Regular processes are forked first (lower PIDs), VIPs forked last
#    - Shared Memory Binary Min-Heap reorders VIPs (Priority 1) to the front
#    - All 5 VIPs acquire seats A1..A5 first; first 3 Regulars acquire A6..A8
# ============================================================================

set -e
trap 'kill -TERM "$SERVER_PID" 2>/dev/null || true; wait "$SERVER_PID" 2>/dev/null || true' EXIT INT TERM

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
SERVER="$PROJECT_DIR/bin/server"
CLIENT="$PROJECT_DIR/bin/client"

TICKETS=8
GATE=4
CLIENTS=20
VIPS=5

cd "$PROJECT_DIR"
make clean && make
rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true

"$SERVER" -t "$TICKETS" -g "$GATE" -s 1 &
SERVER_PID=$!
sleep 1

"$CLIENT" -n "$CLIENTS" -v "$VIPS" -T 3
sleep 1
