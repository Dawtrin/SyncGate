#!/bin/bash
# ============================================================================
#  SyncGate — run_timeout_demo.sh
#  Demo script: Anti-Deadlock & Starvation Prevention via sem_timedwait()
#
#  Demonstrates:
#    - A slow/stuck worker simulates holding the Critical Section for 4 seconds
#    - Other workers waiting with a 2-second timeout (sem_timedwait)
#    - INSTEAD OF DEADLOCK: Other workers detect timeout, rollback, and exit safely!
# ============================================================================

set -e
trap 'kill -TERM "$SERVER_PID" 2>/dev/null || true; wait "$SERVER_PID" 2>/dev/null || true' EXIT INT TERM

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
SERVER="$PROJECT_DIR/bin/server"
CLIENT="$PROJECT_DIR/bin/client"

TICKETS=5
GATE=3
CLIENTS=8
TIMEOUT=2

RED='\033[1;31m'
GREEN='\033[1;32m'
BLUE='\033[1;34m'
YELLOW='\033[1;33m'
CYAN='\033[1;36m'
RESET='\033[0m'

echo -e "${YELLOW}╔══════════════════════════════════════════════════════════════════════════════╗${RESET}"
echo -e "${YELLOW}║         SYNCGATE — DEADLOCK & STARVATION PREVENTION SUITE                    ║${RESET}"
echo -e "${YELLOW}║           Proving Fault Tolerance with POSIX sem_timedwait()                 ║${RESET}"
echo -e "${YELLOW}╚══════════════════════════════════════════════════════════════════════════════╝${RESET}"
echo -e "  • Inventory Capacity : ${GREEN}$TICKETS tickets${RESET}"
echo -e "  • Gate Concurrency   : ${YELLOW}$GATE permits${RESET}"
echo -e "  • Client Workers     : ${BLUE}$CLIENTS processes${RESET}"
echo -e "  • Absolute Timeout   : ${YELLOW}$TIMEOUT seconds (sem_timedwait)${RESET}"
echo -e "  • Fault Injection    : ${RED}[ ⚠ Worker #0 artificially holds lock for 4 seconds ]${RESET}"
echo ""

# Step 1: Build
echo -e " ${BLUE}[1/5]${RESET} Building project binaries..."
cd "$PROJECT_DIR"
make clean
make
echo ""

# Step 2: Cleanup stale IPC resources
echo -e " ${BLUE}[2/5]${RESET} Cleaning up stale IPC resources from /dev/shm..."
rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
echo ""

# Step 3: Start server
echo "[DEMO] Starting server..."
$SERVER -t $TICKETS -g $GATE -s 1 &
SERVER_PID=$!
echo "[DEMO] Server PID: $SERVER_PID"
sleep 1

# Step 4: Run clients with deadlock simulation flag (-d) and timeout (-T 2)
echo ""
echo -e "[DEMO] Launching $CLIENTS workers with ${YELLOW}-T $TIMEOUT -d${RESET}..."
echo -e "[DEMO] Worker #0 will freeze for 4s. Normal sem_wait would DEADLOCK forever."
echo -e "[DEMO] Watch sem_timedwait() detect starvation and save the system:"
echo ""
$CLIENT -n $CLIENTS -T $TIMEOUT -d || true

# Step 5: Wait
sleep 1

# Step 6: Stop server
echo ""
echo "[DEMO] Stopping server (SIGTERM)..."
kill -TERM $SERVER_PID 2>/dev/null || true
wait $SERVER_PID 2>/dev/null || true

# Step 7: Verify cleanup
echo ""
echo "[DEMO] Verifying IPC cleanup..."
echo "[DEMO] Contents of /dev/shm:"
ls -la /dev/shm/ 2>/dev/null | grep -E "shm_ticket|sem_ticket" || echo "[DEMO] No SyncGate IPC resources found. Cleanup OK!"
echo ""

echo "========================================================"
echo "  Deadlock Prevention Demo Complete!"
echo "  Result: System recovered automatically via sem_timedwait()"
echo "========================================================"
