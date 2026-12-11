#!/bin/bash
# ============================================================================
#  SyncGate — run_unsync_demo.sh
#  Demo script: Semaphore OFF (sync=0) — Race Condition Demonstration
#
#  This script demonstrates incorrect behavior WITHOUT synchronization.
#  Expected observations (may vary between runs):
#    - successful_orders may exceed initial tickets (over-selling)
#    - tickets_left may go negative
#    - max_active_clients may exceed gate_limit
#    - Results are non-deterministic due to race conditions
# ============================================================================

set -e
trap 'kill -TERM "$SERVER_PID" 2>/dev/null || true; wait "$SERVER_PID" 2>/dev/null || true' EXIT INT TERM

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"
SERVER="$PROJECT_DIR/bin/server"
CLIENT="$PROJECT_DIR/bin/client"

TICKETS=5
GATE=3
CLIENTS=30

RED='\033[1;31m'
BLUE='\033[1;34m'
YELLOW='\033[1;33m'
RESET='\033[0m'

echo -e "${RED}╔══════════════════════════════════════════════════════════════════════════════╗${RESET}"
echo -e "${RED}║             SYNCGATE — UNSYNCHRONIZED STRESS TEST (RACE DEMO)                ║${RESET}"
echo -e "${RED}║                 WARNING: DATA CORRUPTION & OVER-SELLING EXPECTED             ║${RESET}"
echo -e "${RED}╚══════════════════════════════════════════════════════════════════════════════╝${RESET}"
echo -e "  • Inventory Capacity : ${BLUE}$TICKETS tickets${RESET}"
echo -e "  • Client Workers     : ${BLUE}$CLIENTS processes${RESET} (concurrent fork)"
echo -e "  • Synchronization    : ${RED}[ ⚠ DISABLED — RACE CONDITIONS INTENDED ]${RESET}"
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

# Step 3: Start server WITHOUT sync
echo "[DEMO] Starting server (sync=OFF)..."
$SERVER -t $TICKETS -g $GATE -s 0 &
SERVER_PID=$!
echo "[DEMO] Server PID: $SERVER_PID"
sleep 1

# Step 4: Run clients
echo ""
echo "[DEMO] Running $CLIENTS client processes (NO synchronization)..."
echo ""
$CLIENT -n $CLIENTS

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

echo "============================================"
echo "  Unsynchronized Demo Complete"
echo "  NOTE: Results depend on CPU scheduling"
echo "  and timing. Race conditions may cause"
echo "  over-selling or inconsistent inventory."
echo "============================================"
