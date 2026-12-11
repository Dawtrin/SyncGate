/*
 * ============================================================================
 *  SyncGate — terminal_ui.h
 *  High-Tech CLI Styling, ANSI Colors, Box-Drawing & UI Components
 *
 *  Provides:
 *    - Adaptive ANSI 16/256-color palette (auto-disabled if not a TTY)
 *    - Unicode / UTF-8 Box Drawing borders
 *    - High-density status badges & progress bars
 *    - Formatted tables & invariant verification cards
 * ============================================================================
 */

#ifndef SYNCGATE_TERMINAL_UI_H
#define SYNCGATE_TERMINAL_UI_H

#include <stdio.h>
#include <unistd.h>
#include <string.h>

/* ========================== ANSI Color Codes ============================ */

#define CLR_RESET       "\033[0m"
#define CLR_BOLD        "\033[1m"
#define CLR_DIM         "\033[2m"
#define CLR_ITALIC      "\033[3m"
#define CLR_UNDERLINE   "\033[4m"

/* Regular foreground colors */
#define CLR_BLACK       "\033[30m"
#define CLR_RED         "\033[31m"
#define CLR_GREEN       "\033[32m"
#define CLR_YELLOW      "\033[33m"
#define CLR_BLUE        "\033[34m"
#define CLR_MAGENTA     "\033[35m"
#define CLR_CYAN        "\033[36m"
#define CLR_WHITE       "\033[37m"

/* Bright / Bold foreground colors */
#define CLR_B_RED       "\033[1;31m"
#define CLR_B_GREEN     "\033[1;32m"
#define CLR_B_YELLOW    "\033[1;33m"
#define CLR_B_BLUE      "\033[1;34m"
#define CLR_B_MAGENTA   "\033[1;35m"
#define CLR_B_CYAN      "\033[1;36m"
#define CLR_B_WHITE     "\033[1;37m"

/* Background colors */
#define BG_RED          "\033[41m"
#define BG_GREEN        "\033[42m"
#define BG_YELLOW       "\033[43m"
#define BG_BLUE         "\033[44m"
#define BG_CYAN         "\033[46m"
#define BG_DARK_GRAY    "\033[100m"

/* ========================== UI Badges & Symbols ========================= */

#define SYM_CHECK       "✔"
#define SYM_CROSS       "✖"
#define SYM_WARN        "⚠"
#define SYM_BOLT        "⚡"
#define SYM_LOCK        "🔒"
#define SYM_UNLOCK      "🔓"
#define SYM_TICKET      "🎟"
#define SYM_BULLET      "●"
#define SYM_EMPTY       "○"

/* ========================== Progress Bar Helper ========================= */

/*
 * render_progress_bar:
 * Fills a buffer with a compact visual bar, e.g. "[████░░░░] 50%"
 */
static inline void render_progress_bar(char *buf, size_t buf_size, int current, int total, int width)
{
    if (width <= 0) width = 10;
    if (total <= 0) {
        snprintf(buf, buf_size, "[░░░░░░░░] 0%%");
        return;
    }

    if (current < 0) current = 0;
    if (current > total) current = total;

    int filled = (current * width) / total;
    int empty = width - filled;

    char bar[128] = {0};
    int pos = 0;

    for (int i = 0; i < filled && pos < (int)sizeof(bar) - 8; i++) {
        strcat(bar, "█");
        pos += strlen("█");
    }
    for (int i = 0; i < empty && pos < (int)sizeof(bar) - 8; i++) {
        strcat(bar, "░");
        pos += strlen("░");
    }

    int pct = (current * 100) / total;
    snprintf(buf, buf_size, "[%s] %3d%%", bar, pct);
}

#endif /* SYNCGATE_TERMINAL_UI_H */
