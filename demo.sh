#!/bin/sh
# ============================================================================
#  SyncGate — Interactive Terminal Demo Menu (POSIX /bin/sh)
#  Compatible with FreeBSD (APUE) and Linux. No Python or Bash required.
# ============================================================================

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
cd "$SCRIPT_DIR" || exit 1

C_RESET='\033[0m'
C_BOLD='\033[1m'
C_DIM='\033[2m'
C_RED='\033[1;31m'
C_GREEN='\033[1;32m'
C_YELLOW='\033[1;33m'
C_BLUE='\033[1;34m'
C_MAGENTA='\033[1;35m'
C_CYAN='\033[1;36m'

ensure_built
mkdir -p runtime
touch runtime/server.log() {
    if [ ! -x "bin/server" ] || [ ! -x "bin/client" ]; then
        printf "${C_YELLOW}[BUILD] Chua co binary, dang bien dich...${C_RESET}\n"
        make || {
            printf "${C_RED}[ERR] Bien dich that bai!${C_RESET}\n"
            exit 1
        }
    fi
}

cleanup_ipc() {
    pkill -TERM -x server 2>/dev/null || true
    rm -f /dev/shm/shm_ticket_service /dev/shm/sem.sem_ticket_* 2>/dev/null || true
}

run_scenario() {
    tickets="$1"
    gate="$2"
    sync="$3"
    clients="$4"
    readers="$5"
    vips="$6"
    timeout="$7"
    deadlock="$8"

    cleanup_ipc
    mkdir -p runtime
    printf "\n\n================ [SERVER] New Scenario: tickets=%s gate=%s sync=%s ================\n" "$tickets" "$gate" "$sync" >> runtime/server.log
    ./bin/server -t "$tickets" -g "$gate" -s "$sync" >> runtime/server.log 2>&1 &
    SPID=$!
    sleep 1

    if [ "$deadlock" = "1" ]; then
        ./bin/client -n "$clients" -r "$readers" -v "$vips" -T "$timeout" -d || true
    else
        ./bin/client -n "$clients" -r "$readers" -v "$vips" -T "$timeout" || true
    fi

    sleep 1
    kill -TERM "$SPID" 2>/dev/null || true
    wait "$SPID" 2>/dev/null || true
}

pause_return() {
    printf "\n${C_DIM}Nhan [Enter] de quay lai Menu...${C_RESET}"
    read -r _dummy
}

trap 'cleanup_ipc; exit 0' INT TERM

ensure_built
mkdir -p runtime
touch runtime/server.log

while true; do
    clear 2>/dev/null || true
    printf "${C_CYAN}"
    printf "╔══════════════════════════════════════════════════════════════════════════════╗\n"
    printf "║                  SYNCGATE — BANG CHON KICH BAN DEMO (POSIX)                  ║\n"
    printf "╠════════════════════════════════════════╦═════════════════════════════════════╣\n"
    printf "║  CHUC NANG                             ║  LENH TUONG UNG                     ║\n"
    printf "╠════════════════════════════════════════╬═════════════════════════════════════╣\n"
    printf "║  ${C_GREEN}[1]${C_CYAN} 1. DONG BO (SYNC ON)              ║  ${C_RESET}make sync-demo${C_CYAN}                     ║\n"
    printf "║  ${C_RED}[2]${C_CYAN} 2. LOI RACE CONDITION             ║  ${C_RESET}make unsync-demo${C_CYAN}                   ║\n"
    printf "║  ${C_BLUE}[3]${C_CYAN} 3. READERS-WRITERS                ║  ${C_RESET}make rw-demo${C_CYAN}                       ║\n"
    printf "║  ${C_YELLOW}[4]${C_CYAN} 4. CHONG DEADLOCK                 ║  ${C_RESET}make timeout-demo${C_CYAN}                  ║\n"
    printf "║  ${C_MAGENTA}[5]${C_CYAN} 5. UU TIEN KHACH VIP              ║  ${C_RESET}make vip-demo${C_CYAN}                      ║\n"
    printf "║  ${C_BOLD}[6]${C_CYAN} TUY CHINH THAM SO (CUSTOM)        ║  ${C_RESET}./bin/server & ./bin/client ...${C_CYAN}    ║\n"
    printf "║  ${C_DIM}[7]${C_CYAN} DON DEP IPC & REBUILD             ║  ${C_RESET}pkill server && make clean && make${C_CYAN} ║\n"
    printf "║  ${C_DIM}[0]${C_CYAN} THOAT MENU                        ║  ${C_RESET}exit${C_CYAN}                               ║\n"
    printf "╚════════════════════════════════════════╩═════════════════════════════════════╝${C_RESET}\n"
    printf "  ${C_DIM}Xem giao dien Server o tab khac: tail -f runtime/server.log${C_RESET}\n"
    printf "  ${C_BOLD}Chon so [0-7]: ${C_RESET}"
    read -r choice

    case "$choice" in
        1)
            printf "\n${C_GREEN}>>> Dang chay: make sync-demo (5 ve, Gate 3, 30 clients, sync=1)...${C_RESET}\n\n"
            run_scenario 5 3 1 30 0 0 3 0
            pause_return
            ;;
        2)
            printf "\n${C_RED}>>> Dang chay: make unsync-demo (5 ve, 30 clients, sync=0)...${C_RESET}\n\n"
            run_scenario 5 3 0 30 0 0 3 0
            pause_return
            ;;
        3)
            printf "\n${C_BLUE}>>> Dang chay: make rw-demo (10 ve, Gate 5, 15 Readers + 15 Writers)...${C_RESET}\n\n"
            run_scenario 10 5 1 30 15 0 3 0
            pause_return
            ;;
        4)
            printf "\n${C_YELLOW}>>> Dang chay: make timeout-demo (5 ve, Gate 3, 8 clients, treo 4s, timeout 2s)...${C_RESET}\n\n"
            run_scenario 5 3 1 8 0 0 2 1
            pause_return
            ;;
        5)
            printf "\n${C_MAGENTA}>>> Dang chay: make vip-demo (8 ve, Gate 4, 5 VIP + 15 Regular)...${C_RESET}\n\n"
            run_scenario 8 4 1 20 0 5 3 0
            pause_return
            ;;
        6)
            printf "\n${C_BOLD}--- CAU HINH TUY CHINH ---${C_RESET}\n"
            printf "  So ve (1..32) [mac dinh 5]: "; read -r t; t=${t:-5}
            printf "  Gioi han cong Gate [mac dinh 3]: "; read -r g; g=${g:-3}
            printf "  Che do dong bo (1=ON, 0=OFF) [mac dinh 1]: "; read -r s; s=${s:-1}
            printf "  Tong so clients [mac dinh 30]: "; read -r n; n=${n:-30}
            printf "  So Readers [mac dinh 0]: "; read -r r; r=${r:-0}
            printf "  So VIP [mac dinh 0]: "; read -r v; v=${v:-0}
            printf "  Timeout (giay) [mac dinh 3]: "; read -r to; to=${to:-3}
            printf "  Gia lap treo 4s? (1=Co, 0=Khong) [mac dinh 0]: "; read -r d; d=${d:-0}
            printf "\n${C_CYAN}>>> Lenh tuong ung: ./bin/server -t %s -g %s -s %s & ./bin/client -n %s -r %s -v %s -T %s${C_RESET}\n\n" "$t" "$g" "$s" "$n" "$r" "$v" "$to"
            run_scenario "$t" "$g" "$s" "$n" "$r" "$v" "$to" "$d"
            pause_return
            ;;
        7)
            printf "\n${C_YELLOW}>>> Dang don dep IPC va bien dich lai...${C_RESET}\n"
            cleanup_ipc
            make clean && make
            pause_return
            ;;
        0|q|Q)
            cleanup_ipc
            printf "${C_GREEN}Da don dep va thoat SyncGate Menu.${C_RESET}\n"
            exit 0
            ;;
        *)
            printf "${C_RED}Lua chon khong hop le! Vui long nhap tu 0 den 7.${C_RESET}\n"
            sleep 1
            ;;
    esac
done
