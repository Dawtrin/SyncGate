#!/bin/bash
# ============================================================================
#  SyncGate — run_sync_demo.sh
#  Demo script: Semaphore ON (sync=1)
#
#  This script demonstrates correct behavior with synchronization enabled.
#  Expected results:
#    - successful_orders = 5  (exactly matches initial tickets)
#    - tickets_left      = 0
#    - failed_orders     = 25
#    - max_active_clients <= 3 (gate_limit)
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

GREEN='\033[1;32m'
BLUE='\033[1;34m'
CYAN='\033[1;36m'
YELLOW='\033[1;33m'
RESET='\033[0m'

echo -e "${CYAN}╔══════════════════════════════════════════════════════════════════════════════╗${RESET}"
echo -e "${CYAN}║                SYNCGATE — AUTOMATED SYNCHRONIZED DEMO SUITE                  ║${RESET}"
echo -e "${CYAN}╚══════════════════════════════════════════════════════════════════════════════╝${RESET}"
echo -e "  • Inventory Capacity : ${GREEN}$TICKETS tickets${RESET}"
echo -e "  • Gate Concurrency   : ${YELLOW}$GATE permits${RESET} (Counting Semaphore)"
echo -e "  • Client Workers     : ${BLUE}$CLIENTS processes${RESET} (fork)"
echo -e "  • Synchronization    : ${GREEN}[ ✔ ON — SEMAPHORE PROTECTED ]${RESET}"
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

# Step 4: Run clients
echo ""
echo "[DEMO] Running $CLIENTS client processes..."
echo ""
$CLIENT -n $CLIENTS

# Step 5: Wait a moment for server to update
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
echo "  Synchronized Demo Complete"
echo "============================================"
