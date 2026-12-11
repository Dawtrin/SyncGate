#!/bin/bash
# ============================================================================
#  SyncGate — run_web.sh
#  Launches the Interactive Web Cockpit & API Backend
# ============================================================================

set -e
SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJECT_DIR="$(dirname "$SCRIPT_DIR")"

cd "$PROJECT_DIR"
make all

echo ""
echo "=========================================================="
echo "  Launching SyncGate Interactive Web Cockpit"
echo "  Open your browser at: http://localhost:8080/ui/"
echo "  (Click buttons on the Web UI to run all demos!)"
echo "=========================================================="
echo ""

python3 web_server.py 8080
