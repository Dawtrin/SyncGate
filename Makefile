# ============================================================================
#  SyncGate — Makefile
#  Build system for server and client binaries.
#
#  Targets:
#    all          - Build server and client
#    server       - Build server binary only
#    client       - Build client binary only
#    clean        - Remove binaries and runtime files
#    sync-demo    - Run synchronized demo (sync=1)
#    unsync-demo  - Run unsynchronized demo (sync=0)
#    valgrind     - Run client under Valgrind
# ============================================================================

# Compiler settings (cc works on both Linux/gcc and FreeBSD/clang; override with make CC=gcc)
CC       ?= cc
CFLAGS   = -std=c99 -Wall -Wextra -Wpedantic -g -O0 \
           -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D__BSD_VISIBLE=1
LDFLAGS  = -lpthread -lrt

# Directories
SRC_DIR  = src
INC_DIR  = include
BIN_DIR  = bin

# Source files
SERVER_SRC = $(SRC_DIR)/server.c $(SRC_DIR)/utils.c
CLIENT_SRC = $(SRC_DIR)/client.c $(SRC_DIR)/utils.c

# Targets
SERVER   = $(BIN_DIR)/server
CLIENT   = $(BIN_DIR)/client

# ========================== Build Targets ================================

.PHONY: all server client clean sync-demo unsync-demo rw-demo timeout-demo vip-demo menu valgrind web help

all: $(SERVER) $(CLIENT)
	@echo ""
	@echo "============================================"
	@echo "  Build complete!"
	@echo "  $(SERVER)"
	@echo "  $(CLIENT)"
	@echo "============================================"

$(SERVER): $(SERVER_SRC) $(INC_DIR)/common.h
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) -I$(INC_DIR) -o $@ $(SERVER_SRC) $(LDFLAGS)
	@echo "[BUILD] Server binary created: $@"

$(CLIENT): $(CLIENT_SRC) $(INC_DIR)/common.h
	@mkdir -p $(BIN_DIR)
	$(CC) $(CFLAGS) -I$(INC_DIR) -o $@ $(CLIENT_SRC) $(LDFLAGS)
	@echo "[BUILD] Client binary created: $@"

server: $(SERVER)

client: $(CLIENT)

# ========================== Clean ========================================

clean:
	@echo "[CLEAN] Removing binaries and runtime files..."
	rm -rf $(BIN_DIR)
	rm -rf runtime
	@echo "[CLEAN] Done."

# ========================== Demo Targets =================================

sync-demo: all
	@echo ""
	@echo "============================================"
	@echo "  Running SYNCHRONIZED Demo (sync=1)"
	@echo "  Tickets=5, Gate=3, Clients=30"
	@echo "============================================"
	@echo ""
	@-rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
	@($(SERVER) -t 5 -g 3 -s 1 & \
	SPID=$$!; \
	sleep 1; \
	$(CLIENT) -n 30 || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[DEMO] Sync demo complete. Check results above."

unsync-demo: all
	@echo ""
	@echo "============================================"
	@echo "  Running UNSYNCHRONIZED Demo (sync=0)"
	@echo "  Tickets=5, Gate=3, Clients=30"
	@echo "  WARNING: Race conditions expected!"
	@echo "============================================"
	@echo ""
	@-rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
	@($(SERVER) -t 5 -g 3 -s 0 & \
	SPID=$$!; \
	sleep 1; \
	$(CLIENT) -n 30 || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[DEMO] Unsync demo complete. Check results above."

rw-demo: all
	@echo ""
	@echo "============================================"
	@echo "  Running READERS-WRITERS Demo"
	@echo "  Tickets=10, Gate=5, Workers=30 (15 Readers, 15 Writers)"
	@echo "============================================"
	@echo ""
	@-rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
	@($(SERVER) -t 10 -g 5 -s 1 & \
	SPID=$$!; \
	sleep 1; \
	$(CLIENT) -n 30 -r 15 -T 3 || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[DEMO] Readers-Writers demo complete."

timeout-demo: all
	@echo ""
	@echo "============================================"
	@echo "  Running ANTI-DEADLOCK TIMEOUT Demo"
	@echo "  Simulating stuck worker holding lock for 4s"
	@echo "  Workers timeout safely via sem_timedwait (2s)"
	@echo "============================================"
	@echo ""
	@-rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
	@($(SERVER) -t 5 -g 3 -s 1 & \
	SPID=$$!; \
	sleep 1; \
	$(CLIENT) -n 8 -T 2 -d || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[DEMO] Anti-deadlock timeout demo complete."

vip-demo: all
	@echo ""
	@echo "============================================"
	@echo "  Running VIP PRIORITY QUEUE (Min-Heap) Demo"
	@echo "  Tickets=8, Gate=4, Workers=20 (5 VIPs + 15 Regulars)"
	@echo "============================================"
	@echo ""
	@-rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
	@($(SERVER) -t 8 -g 4 -s 1 & \
	SPID=$$!; \
	sleep 1; \
	$(CLIENT) -n 20 -v 5 -T 3 || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[DEMO] VIP Priority Queue demo complete."

menu: all
	@sh ./demo.sh

web: all
	@echo ""
	@echo "============================================"
	@echo "  Starting SyncGate Interactive Web Cockpit"
	@echo "  URL: http://localhost:8080/ui/"
	@echo "  (Click buttons on UI to run all demos!)"
	@echo "============================================"
	@echo ""
	python3 web_server.py 8080

# ========================== Valgrind =====================================

valgrind: all
	@echo ""
	@echo "============================================"
	@echo "  Running Valgrind Memory Check"
	@echo "============================================"
	@echo ""
	@echo "--- Server (background, limited run) ---"
	@($(SERVER) -t 5 -g 3 -s 1 & \
	SPID=$$!; \
	sleep 1; \
	echo ""; \
	echo "--- Client (1 request under Valgrind) ---"; \
	valgrind --leak-check=full --show-leak-kinds=all $(CLIENT) -n 1 || true; \
	sleep 1; \
	kill -TERM $$SPID 2>/dev/null || true; \
	wait $$SPID 2>/dev/null || true)
	@echo ""
	@echo "[VALGRIND] Complete."

# ========================== Help =========================================

help:
	@echo "SyncGate Makefile Targets:"
	@echo "  make            - Build server and client"
	@echo "  make server     - Build server only"
	@echo "  make client     - Build client only"
	@echo "  make clean      - Remove binaries and runtime files"
	@echo "  make sync-demo   - Run synchronized demo (Semaphore ON)"
	@echo "  make unsync-demo - Run unsynchronized demo (Race Condition)"
	@echo "  make rw-demo     - Run Readers-Writers demo (Parallel Readers)"
	@echo "  make timeout-demo - Run Anti-Deadlock demo (sem_timedwait)"
	@echo "  make vip-demo    - Run VIP Priority Queue demo (Shared Memory Min-Heap)"
	@echo "  make menu        - Launch Interactive Terminal Menu (1-key demo selector)"
	@echo "  make web         - Launch Interactive Web Cockpit (1-Click UI)"
	@echo "  make valgrind    - Run client under Valgrind"
	@echo "  make help       - Show this help"
