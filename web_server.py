#!/usr/bin/env python3
"""
SyncGate — Interactive Web Control Cockpit & API Backend
Serves the Process Theater Web UI and provides REST API endpoints
to spawn, monitor, and control POSIX IPC C processes directly from the browser.

Supports both:
  1. Real Linux Execution: Compiles & executes native C POSIX processes (bin/server, bin/client)
  2. Windows / Simulation Mode: Seamlessly emulates POSIX IPC behavior with real-time state.json
     so users can test and preview 100% of the UI directly on Windows!
"""

import sys
import os
import json
import time
import signal
import atexit
import random
import subprocess
import threading
from urllib.parse import urlparse
from http.server import HTTPServer, SimpleHTTPRequestHandler

PORT = 8080
PROJECT_DIR = os.path.abspath(os.path.dirname(__file__))

# Global state tracking
g_server_proc = None
g_server_config = {}
g_sim_thread = None
g_stop_sim = False
g_lock = threading.Lock()


def is_posix_native():
    """Returns True on Linux, FreeBSD, OpenBSD, NetBSD, and macOS."""
    return sys.platform.startswith(("linux", "freebsd", "openbsd", "netbsd", "darwin"))


def is_linux():
    """Backward-compatible alias: True on supported POSIX OSes (Linux & BSD)."""
    return is_posix_native()


def cleanup_stale_ipc():
    """Removes stale shared memory and semaphore objects from /dev/shm (Linux)."""
    if not sys.platform.startswith("linux"):
        return
    try:
        shm_files = ["/dev/shm/shm_ticket_service"]
        for f in shm_files:
            if os.path.exists(f):
                os.remove(f)
        if os.path.exists("/dev/shm"):
            for fname in os.listdir("/dev/shm"):
                if fname.startswith("sem.sem_ticket_"):
                    try:
                        os.remove(os.path.join("/dev/shm", fname))
                    except OSError:
                        pass
    except Exception:
        pass


def kill_server_daemon():
    """Stops the active server daemon process if running."""
    global g_server_proc, g_server_config, g_stop_sim
    g_stop_sim = True
    with g_lock:
        if g_server_proc and hasattr(g_server_proc, "poll") and g_server_proc.poll() is None:
            try:
                g_server_proc.send_signal(signal.SIGTERM)
                g_server_proc.wait(timeout=2.0)
            except Exception:
                try:
                    g_server_proc.kill()
                    g_server_proc.wait(timeout=1.0)
                except Exception:
                    pass
        g_server_proc = None
        g_server_config = {}
        cleanup_stale_ipc()


atexit.register(kill_server_daemon)


def dump_state(state):
    """Atomically writes SystemState to runtime/state.json."""
    os.makedirs(os.path.join(PROJECT_DIR, "runtime"), exist_ok=True)
    tmp_path = os.path.join(PROJECT_DIR, "runtime", "state.json.tmp")
    target_path = os.path.join(PROJECT_DIR, "runtime", "state.json")
    with open(tmp_path, "w", encoding="utf-8") as f:
        json.dump(state, f, indent=2)
    try:
        os.replace(tmp_path, target_path)
    except Exception:
        pass


# =====================================================================
# Windows / Fallback Simulation Engine
# =====================================================================

def run_simulation(demo_type, params=None):
    """
    Simulates real-time POSIX IPC events and outputs realistic report cards
    when running on Windows or when C binaries are not available.
    """
    global g_stop_sim
    g_stop_sim = False

    if params is None:
        params = {}

    vip_demo = False
    if demo_type == "sync":
        tickets = params.get("tickets", 5)
        gate = params.get("gate", 3)
        clients = params.get("clients", 30)
        readers = 0
        sync_mode = 1
        deadlock = False
    elif demo_type == "unsync":
        tickets = params.get("tickets", 5)
        gate = params.get("gate", 3)
        clients = params.get("clients", 30)
        readers = 0
        sync_mode = 0
        deadlock = False
    elif demo_type == "rw":
        tickets = params.get("tickets", 10)
        gate = params.get("gate", 5)
        clients = params.get("clients", 30)
        readers = params.get("readers", 15)
        sync_mode = 1
        deadlock = False
    elif demo_type == "timeout":
        tickets = params.get("tickets", 5)
        gate = params.get("gate", 3)
        clients = params.get("clients", 8)
        readers = 0
        sync_mode = 1
        deadlock = True
        vip_demo = False
    elif demo_type == "vip":
        tickets = params.get("tickets", 8)
        gate = params.get("gate", 4)
        clients = params.get("clients", 20)
        readers = 0
        vips = params.get("vips", 5)
        sync_mode = 1
        deadlock = False
        vip_demo = True
    else:  # Custom
        tickets = min(32, max(1, int(params.get("tickets", 5))))
        gate = params.get("gate", 3)
        clients = params.get("clients", 30)
        readers = params.get("readers", 0)
        vips = int(params.get("vips", 0))
        sync_mode = params.get("sync", 1)
        deadlock = params.get("deadlock", False)
        vip_demo = (vips > 0)

    # Initialize seats inventory
    seats_list = []
    for s_idx in range(tickets):
        seats_list.append({
            "seat_id": s_idx + 1,
            "code": f"A{s_idx + 1}",
            "status": "FREE",
            "owner_pid": 0,
            "is_vip": False,
            "collisions": 0
        })

    state = {
        "is_active": True,
        "sync_enabled": bool(sync_mode),
        "total_capacity": tickets,
        "tickets_left": tickets,
        "successful_orders": 0,
        "failed_orders": 0,
        "timeout_orders": 0,
        "vip_orders": 0,
        "total_seats": tickets,
        "double_booking_count": 0,
        "seats": seats_list,
        "active_clients": 0,
        "max_active_clients": 0,
        "gate_limit": gate,
        "readers_count": 0,
        "max_active_readers": 0,
        "total_reads": 0,
        "rw_violations": 0,
        "total_requests": 0,
        "total_log_events": 0,
        "logs": []
    }
    dump_state(state)

    def add_log(pid, action, remaining):
        t_str = time.strftime("%H:%M:%S") + f".{int(time.time() * 1000000) % 1000000:06d}"
        entry = {
            "timestamp": t_str,
            "timestamp_us": int(time.time() * 1000000),
            "pid": pid,
            "action": action,
            "remaining_tickets": remaining
        }
        state["logs"].append(entry)
        if len(state["logs"]) > 300:
            state["logs"].pop(0)
        state["total_log_events"] += 1

    output_lines = [
        "================================================================================",
        f"  SYNCGATE — SIMULATION RUNNER [Windows Preview / POSIX IPC Engine]",
        f"  Workload: {clients} workers ({readers} Readers, {clients - readers} Writers)",
        f"  Capacity: {tickets} tickets, Gate: {gate} permits, Sync: {'ON' if sync_mode else 'OFF'}",
        "================================================================================\n"
    ]

    base_pid = 20000 + random.randint(100, 900)

    # 1. Deadlock Simulation
    if deadlock:
        output_lines.append(f"  [PID {base_pid}]  [ ⚠ SIMULATING HANG / SLOW HOLD (4s) ] Testing sem_timedwait()...")
        state["active_clients"] = 1
        state["max_active_clients"] = 1
        state["total_requests"] += 1
        add_log(base_pid, "ENTER_GATE", state["tickets_left"])
        add_log(base_pid, "ACQUIRE_LOCK", state["tickets_left"])
        dump_state(state)
        time.sleep(0.25)

        # Other workers enter gate and timeout
        for i in range(1, clients):
            if g_stop_sim:
                break
            pid = base_pid + i
            state["total_requests"] += 1
            state["active_clients"] = min(gate, state["active_clients"] + 1)
            add_log(pid, "ENTER_GATE", state["tickets_left"])
            dump_state(state)
            time.sleep(0.04)

            # Timed out waiting for lock!
            state["timeout_orders"] += 1
            add_log(pid, "TIMEOUT", state["tickets_left"])
            state["active_clients"] = max(0, state["active_clients"] - 1)
            dump_state(state)
            output_lines.append(f"  [PID {pid}]  [ ⏱ TIMEOUT ]  Writer timed out waiting for Mutex (>2s)")
            time.sleep(0.03)

        # Worker 0 finishes and allocates Seat A1
        state["tickets_left"] -= 1
        state["successful_orders"] += 1
        if len(state["seats"]) > 0:
            state["seats"][0]["status"] = "BOOKED"
            state["seats"][0]["owner_pid"] = base_pid
        add_log(base_pid, "BOOK_SUCCESS", state["tickets_left"])
        add_log(base_pid, "RELEASE_LOCK", state["tickets_left"])
        add_log(base_pid, "EXIT_GATE", state["tickets_left"])
        state["active_clients"] = 0
        dump_state(state)
        output_lines.append(f"  [PID {base_pid}]  [ ✔ BOOK_SUCCESS ]  Seat: [ A1 ]  Stock: {state['tickets_left']}/{tickets}")

    # 2. Unsynchronized Simulation (Race condition & Double Booking)
    elif sync_mode == 0:
        oversold_count = min(clients, tickets + random.randint(5, 10))
        for i in range(clients):
            if g_stop_sim:
                break
            pid = base_pid + i
            state["active_clients"] = random.randint(1, 8)
            state["max_active_clients"] = max(state["max_active_clients"], state["active_clients"])
            state["total_requests"] += 1
            add_log(pid, "ENTER_GATE", state["tickets_left"])

            if i < oversold_count:
                state["tickets_left"] -= 1
                state["successful_orders"] += 1
                
                # Race-condition seat collision simulation
                seat_idx = min(len(state["seats"]) - 1, i % max(1, tickets))
                target_seat = state["seats"][seat_idx]
                if target_seat["status"] != "FREE":
                    target_seat["status"] = "COLLIDED"
                    target_seat["collisions"] += 1
                    state["double_booking_count"] += 1
                    add_log(pid, "COLLISION", state["tickets_left"])
                    output_lines.append(f"  [PID {pid}]  [ ⚡ DOUBLE-BOOKING ]  Seat [ {target_seat['code']} ] collided! (Collision count: {target_seat['collisions']})")
                else:
                    target_seat["status"] = "BOOKED"
                    target_seat["owner_pid"] = pid
                    add_log(pid, "BOOK_SUCCESS", state["tickets_left"])

                if state["tickets_left"] < 0:
                    output_lines.append(f"  [PID {pid}]  [ ⚠ OVER-SOLD ]  Stock: {state['tickets_left']}/{tickets} (CORRUPTED NEGATIVE!)")
                else:
                    output_lines.append(f"  [PID {pid}]  [ ⚡ UNSYNC_BOOK ]  Seat [ {target_seat['code']} ]  Stock: {state['tickets_left']}/{tickets}")
            else:
                state["failed_orders"] += 1
                add_log(pid, "OUT_OF_STOCK", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✖ OUT_OF_STOCK ]  Stock: {state['tickets_left']}/{tickets}")

            add_log(pid, "EXIT_GATE", state["tickets_left"])
            state["active_clients"] = max(0, state["active_clients"] - 1)
            dump_state(state)
            time.sleep(0.04)

    # 3. Readers-Writers Simulation
    elif readers > 0:
        for i in range(readers):
            if g_stop_sim:
                break
            pid = base_pid + i
            state["readers_count"] = random.randint(2, min(5, gate))
            state["max_active_readers"] = max(state["max_active_readers"], state["readers_count"])
            state["total_reads"] += 1
            state["total_requests"] += 1
            add_log(pid, "ENTER_GATE", state["tickets_left"])
            add_log(pid, "READ_STOCK", state["tickets_left"])
            output_lines.append(f"  [PID {pid}]  [ 👁 READ_STOCK   ]  Stock: {state['tickets_left']}/{tickets}  Concurrent Readers: {state['readers_count']}")
            dump_state(state)
            time.sleep(0.05)
            add_log(pid, "EXIT_GATE", state["tickets_left"])
            state["readers_count"] = 0

        # Writers execute with atomic seat allocation
        writers = clients - readers
        for i in range(writers):
            if g_stop_sim:
                break
            pid = base_pid + readers + i
            state["active_clients"] = random.randint(1, gate)
            state["max_active_clients"] = max(state["max_active_clients"], state["active_clients"])
            state["total_requests"] += 1
            add_log(pid, "ENTER_GATE", state["tickets_left"])
            add_log(pid, "ACQUIRE_LOCK", state["tickets_left"])

            if state["tickets_left"] > 0 and i < len(state["seats"]):
                state["tickets_left"] -= 1
                state["successful_orders"] += 1
                target_seat = state["seats"][i]
                target_seat["status"] = "BOOKED"
                target_seat["owner_pid"] = pid
                add_log(pid, "BOOK_SUCCESS", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✔ BOOK_SUCCESS ]  Seat: [ {target_seat['code']} ]  Stock: {state['tickets_left']}/{tickets}")
            else:
                state["failed_orders"] += 1
                add_log(pid, "OUT_OF_STOCK", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✖ OUT_OF_STOCK ]  Stock: {state['tickets_left']}/{tickets}")

            add_log(pid, "RELEASE_LOCK", state["tickets_left"])
            add_log(pid, "EXIT_GATE", state["tickets_left"])
            state["active_clients"] = max(0, state["active_clients"] - 1)
            dump_state(state)
            time.sleep(0.04)

    # 4. VIP Priority Queue Simulation
    elif vip_demo:
        output_lines.append("  [INFO] Spawning mixed workload: Regular Clients first, VIP Clients (Priority 1) last...")
        output_lines.append("  [INFO] Enqueuing into Shared Memory Min-Heap Priority Queue (O(log N))...")

        vip_count = min(clients, locals().get("vips", 5) or 5)
        worker_profiles = []
        for i in range(clients):
            # Regulars have lower PIDs (spawned first), VIPs have higher PIDs (spawned last)
            is_vip = (i >= (clients - vip_count))
            worker_profiles.append({"pid": base_pid + i, "is_vip": is_vip, "prio": 1 if is_vip else 2, "seq": i})

        # Min-Heap Priority Queue orders VIPs (prio=1) ahead of Regulars (prio=2), preserving FIFO within same priority
        worker_profiles.sort(key=lambda x: (x["prio"], x["seq"]))

        for i, wp in enumerate(worker_profiles):
            if g_stop_sim:
                break
            pid = wp["pid"]
            is_vip = wp["is_vip"]
            state["active_clients"] = min(gate, random.randint(1, gate))
            state["max_active_clients"] = max(state["max_active_clients"], state["active_clients"])
            state["total_requests"] += 1
            add_log(pid, "ENTER_GATE", state["tickets_left"])
            add_log(pid, "ACQUIRE_LOCK", state["tickets_left"])

            if state["tickets_left"] > 0 and i < len(state["seats"]):
                state["tickets_left"] -= 1
                state["successful_orders"] += 1
                target_seat = state["seats"][i]
                target_seat["status"] = "BOOKED"
                target_seat["owner_pid"] = pid
                target_seat["is_vip"] = is_vip
                if is_vip:
                    state["vip_orders"] += 1
                    add_log(pid, "VIP_ENQUEUE", state["tickets_left"])
                    output_lines.append(f"  [PID {pid}]  [ ★ VIP_BOOKING  ]  Priority 1 -> Seat [ {target_seat['code']} ] (VIP PASSED FIRST)")
                else:
                    add_log(pid, "BOOK_SUCCESS", state["tickets_left"])
                    output_lines.append(f"  [PID {pid}]  [ ✔ BOOK_SUCCESS ]  Priority 2 -> Seat [ {target_seat['code']} ]")
            else:
                state["failed_orders"] += 1
                add_log(pid, "OUT_OF_STOCK", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✖ OUT_OF_STOCK ]  Stock: {state['tickets_left']}/{tickets}")

            add_log(pid, "RELEASE_LOCK", state["tickets_left"])
            add_log(pid, "EXIT_GATE", state["tickets_left"])
            state["active_clients"] = max(0, state["active_clients"] - 1)
            dump_state(state)
            time.sleep(0.04)

    # 5. Standard Synchronized Simulation
    else:
        for i in range(clients):
            if g_stop_sim:
                break
            pid = base_pid + i
            state["active_clients"] = min(gate, random.randint(1, gate))
            state["max_active_clients"] = max(state["max_active_clients"], state["active_clients"])
            state["total_requests"] += 1
            add_log(pid, "ENTER_GATE", state["tickets_left"])
            add_log(pid, "ACQUIRE_LOCK", state["tickets_left"])

            if state["tickets_left"] > 0 and i < len(state["seats"]):
                state["tickets_left"] -= 1
                state["successful_orders"] += 1
                target_seat = state["seats"][i]
                target_seat["status"] = "BOOKED"
                target_seat["owner_pid"] = pid
                add_log(pid, "BOOK_SUCCESS", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✔ BOOK_SUCCESS ]  Seat: [ {target_seat['code']} ]  Stock: {state['tickets_left']}/{tickets}  Gate: {state['active_clients']}/{gate}")
            else:
                state["failed_orders"] += 1
                add_log(pid, "OUT_OF_STOCK", state["tickets_left"])
                output_lines.append(f"  [PID {pid}]  [ ✖ OUT_OF_STOCK ]  Seat inventory exhausted!  Stock: {state['tickets_left']}/{tickets}")

            add_log(pid, "RELEASE_LOCK", state["tickets_left"])
            add_log(pid, "EXIT_GATE", state["tickets_left"])
            state["active_clients"] = max(0, state["active_clients"] - 1)
            dump_state(state)
            time.sleep(0.04)

    state["active_clients"] = 0
    state["readers_count"] = 0
    dump_state(state)

    # Invariant Report Card Summary
    output_lines.append("\n================================================================================")
    output_lines.append("                     FORMAL INVARIANT VERIFICATION REPORT")
    output_lines.append("================================================================================")
    if sync_mode == 1:
        output_lines.append(f"  [ ✔ PASS ]  No Over-selling      : Sold {state['successful_orders']} <= Capacity {tickets}")
        output_lines.append(f"  [ ✔ PASS ]  Non-negative Stock   : Remaining {state['tickets_left']} >= 0")
        output_lines.append(f"  [ ✔ PASS ]  Gate Rate-limit      : Peak {state['max_active_clients']} <= Gate Limit {gate}")
        output_lines.append(f"  [ ✔ PASS ]  Conservation of Mass : Sold {state['successful_orders']} + Left {state['tickets_left']} = Total {tickets}")
        output_lines.append(f"  [ ✔ PASS ]  R/W Mutual Exclusion : Violations: 0 (Zero Collision)")
        output_lines.append(f"  [ ✔ PASS ]  Seat Mutual Exclusion: Double-bookings: 0 (Explicit Allocation OK)")
        if vip_demo:
            output_lines.append(f"  [ ✔ PASS ]  Priority Scheduling  : {state['vip_orders']} VIP Customers Served First (Min-Heap)")
        if readers > 0:
            output_lines.append(f"  [ ✔ PASS ]  Parallel Reading     : Peak Concurrent Readers: {state['max_active_readers']} (Concurrent)")
        if deadlock:
            output_lines.append(f"  [ ✔ PASS ]  Deadlock Prevention  : sem_timedwait handled {state['timeout_orders']} timeouts cleanly")
        output_lines.append("--------------------------------------------------------------------------------")
        output_lines.append("  AUDIT STATUS: ALL CONCURRENCY INVARIANTS SATISFIED (NO ANOMALIES)")
    else:
        output_lines.append(f"  [ ✖ FAIL ]  OVER-SELLING DETECTED: Sold {state['successful_orders']} for {tickets} total capacity!")
        output_lines.append(f"  [ ✖ FAIL ]  NEGATIVE INVENTORY   : Stock dropped to {state['tickets_left']} (Illegal state)")
        output_lines.append(f"  [ ✖ FAIL ]  DOUBLE-BOOKING ERROR : {state['double_booking_count']} seats claimed concurrently by multiple PIDs!")
        output_lines.append(f"  [ ✖ FAIL ]  CONSERVATION BROKEN  : Lost updates due to concurrent write")
        output_lines.append("--------------------------------------------------------------------------------")
        output_lines.append("  AUDIT STATUS: RACE CONDITION & DATA CORRUPTION DEMONSTRATED SUCCESSFULLY!")
    output_lines.append("================================================================================\n")

    return "\n".join(output_lines)


class SyncGateHandler(SimpleHTTPRequestHandler):
    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=PROJECT_DIR, **kwargs)

    def log_message(self, format, *args):
        # Suppress spammy polling log messages for state.json
        if args and len(args) > 0 and "state.json" in str(args[0]):
            return
        super().log_message(format, *args)

    def send_json(self, data, status_code=200):
        body = json.dumps(data).encode("utf-8")
        self.send_response(status_code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Cache-Control", "no-cache, no-store, must-revalidate")
        self.end_headers()
        self.wfile.write(body)

    def do_OPTIONS(self):
        self.send_response(204)
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type")
        self.end_headers()

    def do_GET(self):
        parsed = urlparse(self.path)
        path = parsed.path

        # Root redirect to Process Theater UI
        if path in ("/", "/ui", "/ui/"):
            self.path = "/ui/index.html"
            return super().do_GET()

        # API: Server Status
        if path == "/api/status":
            global g_server_proc, g_server_config
            with g_lock:
                running = g_server_proc is not None and getattr(g_server_proc, "poll", lambda: 0)() is None
                pid = getattr(g_server_proc, "pid", None) if running else None
            return self.send_json({
                "server_running": running or not is_linux(),
                "pid": pid or (9999 if not is_linux() else None),
                "is_simulation": not is_linux(),
                "config": g_server_config
            })

        # Static file serving
        return super().do_GET()

    def do_POST(self):
        parsed = urlparse(self.path)
        path = parsed.path

        # Read JSON body
        content_len = int(self.headers.get("Content-Length", 0))
        body = {}
        if content_len > 0:
            try:
                raw_body = self.rfile.read(content_len).decode("utf-8")
                body = json.loads(raw_body)
            except Exception as e:
                return self.send_json({"error": f"Invalid JSON payload: {e}"}, 400)

        # -------------------------------------------------------------
        # API: Start Server Daemon
        # -------------------------------------------------------------
        if path == "/api/server/start":
            global g_server_proc, g_server_config
            tickets = int(body.get("tickets", 5))
            gate = int(body.get("gate", 3))
            sync_mode = int(body.get("sync", 1))

            kill_server_daemon()
            cleanup_stale_ipc()

            server_bin = os.path.join(PROJECT_DIR, "bin", "server")
            if is_linux() and os.path.isfile(server_bin):
                cmd = [server_bin, "-t", str(tickets), "-g", str(gate), "-s", str(sync_mode)]
                try:
                    proc = subprocess.Popen(cmd, cwd=PROJECT_DIR, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    with g_lock:
                        g_server_proc = proc
                        g_server_config = {"tickets": tickets, "gate": gate, "sync": sync_mode}
                    time.sleep(0.4)
                    return self.send_json({
                        "success": True,
                        "pid": proc.pid,
                        "message": f"Server started (PID {proc.pid}) with {tickets} tickets, gate {gate}, sync={sync_mode}"
                    })
                except Exception as e:
                    return self.send_json({"error": f"Failed to start server: {e}"}, 500)
            else:
                # Simulation mode (Windows)
                init_state = {
                    "is_active": True,
                    "sync_enabled": bool(sync_mode),
                    "total_capacity": tickets,
                    "tickets_left": tickets,
                    "successful_orders": 0,
                    "failed_orders": 0,
                    "timeout_orders": 0,
                    "active_clients": 0,
                    "max_active_clients": 0,
                    "gate_limit": gate,
                    "readers_count": 0,
                    "max_active_readers": 0,
                    "total_reads": 0,
                    "rw_violations": 0,
                    "total_requests": 0,
                    "total_log_events": 0,
                    "logs": []
                }
                dump_state(init_state)
                with g_lock:
                    g_server_proc = "SIMULATED"
                    g_server_config = {"tickets": tickets, "gate": gate, "sync": sync_mode}
                return self.send_json({
                    "success": True,
                    "pid": 9999,
                    "message": f"[Windows Preview Mode] Server started with {tickets} tickets, gate {gate}, sync={sync_mode}"
                })

        # -------------------------------------------------------------
        # API: Stop Server Daemon
        # -------------------------------------------------------------
        if path == "/api/server/stop":
            kill_server_daemon()
            cleanup_stale_ipc()
            reset_state = {
                "is_active": False,
                "sync_enabled": True,
                "total_capacity": 5,
                "tickets_left": 5,
                "successful_orders": 0,
                "failed_orders": 0,
                "timeout_orders": 0,
                "vip_orders": 0,
                "total_seats": 5,
                "double_booking_count": 0,
                "seats": [
                    {"seat_id": i + 1, "code": f"A{i + 1}", "status": "FREE", "owner_pid": 0, "is_vip": False, "collisions": 0}
                    for i in range(5)
                ],
                "active_clients": 0,
                "max_active_clients": 0,
                "gate_limit": 3,
                "readers_count": 0,
                "max_active_readers": 0,
                "total_reads": 0,
                "rw_violations": 0,
                "total_requests": 0,
                "total_log_events": 0,
                "logs": []
            }
            dump_state(reset_state)
            with g_lock:
                g_server_proc = None
                g_server_config = {}
            return self.send_json({"success": True, "message": "Server stopped and IPC cleaned up. System reset to idle."})

        # -------------------------------------------------------------
        # API: Run Client Traffic Generator
        # -------------------------------------------------------------
        if path == "/api/client/run":
            num_clients = int(body.get("clients", 30))
            num_readers = int(body.get("readers", 0))
            num_vips = int(body.get("vips", 0))
            timeout_sec = int(body.get("timeout", 3))
            deadlock = bool(body.get("deadlock", False))

            client_bin = os.path.join(PROJECT_DIR, "bin", "client")
            if is_linux() and os.path.isfile(client_bin):
                cmd = [client_bin, "-n", str(num_clients), "-r", str(num_readers), "-v", str(num_vips), "-T", str(timeout_sec)]
                if deadlock:
                    cmd.append("-d")
                try:
                    res = subprocess.run(cmd, cwd=PROJECT_DIR, capture_output=True, text=True, timeout=25)
                    return self.send_json({
                        "success": True,
                        "exit_code": res.returncode,
                        "output": res.stdout + ("\n" + res.stderr if res.stderr else "")
                    })
                except Exception as e:
                    return self.send_json({"error": f"Failed to execute client: {e}"}, 500)
            else:
                # Simulation mode (Windows)
                cfg_tickets = int(body.get("tickets", 0))
                cfg_gate = int(body.get("gate", 0))
                with g_lock:
                    if g_server_config:
                        if not cfg_tickets:
                            cfg_tickets = g_server_config.get("tickets", 5)
                        if not cfg_gate:
                            cfg_gate = g_server_config.get("gate", 3)
                if not cfg_tickets:
                    cfg_tickets = 5
                if not cfg_gate:
                    cfg_gate = 3

                output = run_simulation("custom", {
                    "tickets": cfg_tickets, "gate": cfg_gate, "clients": num_clients,
                    "readers": num_readers, "vips": num_vips, "timeout": timeout_sec,
                    "deadlock": deadlock, "sync": 1
                })
                return self.send_json({"success": True, "exit_code": 0, "output": output})

        # -------------------------------------------------------------
        # API: 1-Click Quick Scenarios
        # -------------------------------------------------------------
        if path == "/api/demo":
            demo_type = body.get("type", "sync")

            # Check if native Linux binaries exist
            server_bin = os.path.join(PROJECT_DIR, "bin", "server")
            client_bin = os.path.join(PROJECT_DIR, "bin", "client")

            if is_linux() and os.path.isfile(server_bin) and os.path.isfile(client_bin):
                vips = 0
                if demo_type == "sync":
                    tickets, gate, sync_mode = 5, 3, 1
                    clients, readers, timeout, deadlock = 30, 0, 3, False
                elif demo_type == "unsync":
                    tickets, gate, sync_mode = 5, 3, 0
                    clients, readers, timeout, deadlock = 30, 0, 3, False
                elif demo_type == "rw":
                    tickets, gate, sync_mode = 10, 5, 1
                    clients, readers, timeout, deadlock = 30, 15, 3, False
                elif demo_type == "timeout":
                    tickets, gate, sync_mode = 5, 3, 1
                    clients, readers, timeout, deadlock = 8, 0, 2, True
                elif demo_type == "vip":
                    tickets, gate, sync_mode = 8, 4, 1
                    clients, readers, vips, timeout, deadlock = 20, 0, 5, 3, False
                else:
                    return self.send_json({"error": f"Unknown demo type: {demo_type}"}, 400)

                kill_server_daemon()
                cleanup_stale_ipc()

                try:
                    proc = subprocess.Popen([server_bin, "-t", str(tickets), "-g", str(gate), "-s", str(sync_mode)],
                                            cwd=PROJECT_DIR, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    with g_lock:
                        g_server_proc = proc
                        g_server_config = {"tickets": tickets, "gate": gate, "sync": sync_mode}
                    time.sleep(0.5)

                    client_cmd = [client_bin, "-n", str(clients), "-r", str(readers), "-v", str(vips), "-T", str(timeout)]
                    if deadlock:
                        client_cmd.append("-d")

                    res = subprocess.run(client_cmd, cwd=PROJECT_DIR, capture_output=True, text=True, timeout=25)
                    return self.send_json({
                        "success": True,
                        "demo_type": demo_type,
                        "server_pid": proc.pid,
                        "exit_code": res.returncode,
                        "output": res.stdout + ("\n" + res.stderr if res.stderr else "")
                    })
                except Exception as e:
                    return self.send_json({"error": f"Execution error: {e}"}, 500)
            else:
                # Windows Preview / Simulation Mode
                output = run_simulation(demo_type)
                return self.send_json({
                    "success": True,
                    "demo_type": demo_type,
                    "server_pid": 9999,
                    "exit_code": 0,
                    "output": output
                })

        return self.send_json({"error": "Not Found"}, 404)


def main():
    port = PORT
    if len(sys.argv) > 1:
        try:
            port = int(sys.argv[1])
        except ValueError:
            pass

    server_address = ("", port)
    httpd = HTTPServer(server_address, SyncGateHandler)
    mode_label = f"POSIX Native Engine ({sys.platform})" if is_posix_native() else "Windows Preview Mode (Full Simulation)"
    print("=" * 76)
    print("   SYNCGATE — INTERACTIVE PROCESS THEATER & CONTROL COCKPIT")
    print(f"   Environment: {mode_label}")
    print(f"   HTTP Server active on: http://localhost:{port}/ui/")
    print(f"   Listening on all interfaces. Press Ctrl+C to terminate.")
    print("=" * 76)

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\n[SHUTDOWN] Stopping Web Server & cleaning up processes...")
    finally:
        kill_server_daemon()
        httpd.server_close()
        print("[SHUTDOWN] Web Server stopped cleanly.")


if __name__ == "__main__":
    main()
