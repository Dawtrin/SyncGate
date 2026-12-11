@echo off
title SyncGate - Process Theater & Cockpit
cd /d "%~dp0"

echo ==========================================================
echo    SYNCGATE - IPC PROCESS THEATER
echo    Starting Python Web Server on port 8080...
echo ==========================================================

:: Kiem tra xem server da chay chua, neu chua thi bat
netstat -ano | findstr :8080 >nul 2>&1
if %errorlevel% neq 0 (
    start /b python web_server.py 8080
    timeout /t 2 /nobreak >nul
) else (
    echo [INFO] Web Server dang chay tren cong 8080.
)

:: Tu dong mo trinh duyet mac dinh
echo [INFO] Dang mo Dashboard tren trinh duyet...
start http://localhost:8080/ui/

echo.
echo [SAN SANG] Dashboard da san sang!
echo Dong cua so nay khong anh huong neu ban de server chay ngam.
pause
