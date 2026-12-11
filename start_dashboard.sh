#!/bin/bash
# SyncGate — 1-Click Dashboard Launcher for Linux
cd "$(dirname "$0")"

echo "=========================================================="
echo "   SYNCGATE — IPC PROCESS THEATER (LINUX)"
echo "   Checking & Starting Web Server on port 8080..."
echo "=========================================================="

if ! lsof -i:8080 >/dev/null 2>&1; then
    python3 web_server.py 8080 >/dev/null 2>&1 &
    sleep 1
    echo "[INFO] Python Web Server started in background."
else
    echo "[INFO] Web Server already running on port 8080."
fi

echo "[INFO] Opening browser..."
if which xdg-open > /dev/null; then
    xdg-open http://localhost:8080/ui/
elif which gnome-open > /dev/null; then
    gnome-open http://localhost:8080/ui/
else
    echo "Please open http://localhost:8080/ui/ in your browser."
fi
