#!/bin/bash
# ============================================================================
#  SyncGate — run_rw_demo.sh
#  Demo script: Classic Readers-Writers Problem using POSIX Semaphores
#
#  Demonstrates:
#    - Multiple Reader processes reading inventory concurrently (max_active_readers >= 1)
#    - Writer processes acquiring exclusive lock to purchase tickets
#    - Mutual exclusion: Zero collisions between Readers and Writers
# ============================================================================

set -e
trap 'kill -TERM "$SERVER_PID" 2>/dev/null || true; wait "$SERVER_PID" 2>/dev/null || true' EXIT INT TERM

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
SERVER="$PROJECT_DIR/bin/server"
CLIENT="$PROJECT_DIR/bin/client"

TICKETS=10
GATE=5
TOTAL_WORKERS=30
READERS=15

GREEN='\033[1;32m'
BLUE='\033[1;34m'
CYAN='\033[1;36m'
YELLOW='\033[1;33m'
MAGENTA='\033[1;35m'
RESET='\033[0m'

echo -e "${CYAN}╔══════════════════════════════════════════════════════════════════════════════╗${RESET}"
echo -e "${CYAN}║         SYNCGATE — READERS-WRITERS PROBLEM (POSIX SEMAPHORES DEMO)           ║${RESET}"
echo -e "${CYAN}║             First Readers-Writers Pattern (Courtois et al. 1971)             ║${RESET}"
echo -e "${CYAN}╚══════════════════════════════════════════════════════════════════════════════╝${RESET}"
echo -e "  • Total Inventory    : ${GREEN}$TICKETS tickets${RESET}"
echo -e "  • Admission Gate     : ${YELLOW}$GATE permits${RESET} (/sem_ticket_gate Counting Semaphore)"
echo -e "  • Reader Fleet (View): ${MAGENTA}$READERS processes${RESET} (Can read in parallel)"
echo -e "  • Writer Fleet (Book): ${BLUE}$((TOTAL_WORKERS - READERS)) processes${RESET} (Exclusive access via /sem_ticket_mutex)"
echo -e "  • Readers Mutex Lock : ${GREEN}/sem_ticket_rmutex${RESET} (Protects readers_count)"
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

# Step 4: Run clients in Readers-Writers mode
echo ""
echo -e "[DEMO] Launching $TOTAL_WORKERS concurrent workers (${MAGENTA}$READERS Readers${RESET} + ${BLUE}$((TOTAL_WORKERS - READERS)) Writers${RESET})..."
echo ""
$CLIENT -n $TOTAL_WORKERS -r $READERS -T 3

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
echo "  Readers-Writers Demo Complete!"
echo "  Demonstrated: Parallel Reading + Exclusive Writing"
echo "========================================================"
