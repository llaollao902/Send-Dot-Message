/* terminal.c -- simple ANSI screen control and keyboard polling.
 *
 * The screen is a list of numbered text lines.  term_put_line() moves the cursor
 * to a line and writes the text there (ESC[K clears what is left of the old line),
 * so a screen is just "put these lines at these rows".
 *
 *   Linux:   keys are read with termios (no Enter needed, no echo).
 *   Windows: keys are read with _kbhit()/_getch(); ANSI colours are switched on.
 */
#define _POSIX_C_SOURCE 200809L
#include "terminal.h"
#include <stdlib.h>
#include <string.h>
#include <signal.h>

#ifdef _WIN32
#  include <windows.h>
#  include <conio.h>
#  include <io.h>
#  define MW_ISATTY(fd) _isatty(fd)
#else
#  include <unistd.h>
#  include <termios.h>
#  include <sys/ioctl.h>
#  define MW_ISATTY(fd) isatty(fd)
#endif

static volatile sig_atomic_t g_active;                        /* 1 between term_init() and term_shutdown() */
static void on_ctrl_c(int sig);

#ifdef _WIN32
static DWORD g_old_out_mode;
#else
static struct termios g_old_tio;            /* the terminal settings to give back */

// raw = 1: keys arrive at once and are not echoed
// raw = 0: normal typing

static void set_raw(int raw) {
    struct termios t = g_old_tio;
    if (raw) {
        t.c_lflag &= (tcflag_t)~(ICANON | ECHO);
        t.c_cc[VMIN] = 0;                   // read() does not wait
        t.c_cc[VTIME] = 0;                  // it returns 0 if no key
    }
    tcsetattr(0, TCSANOW, &t);
}
#endif

void term_init(void) {
    // if the terminal is already active or not interactive, do nothing
    if (g_active || !term_is_interactive()) return;

// Windows: enable ANSI escape codes
#ifdef _WIN32
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!GetConsoleMode(out, &g_old_out_mode)) return;
    SetConsoleMode(out, g_old_out_mode | 0x0004);   // ENABLE_VIRTUAL_TERMINAL_PROCESSING

// Linux: save the current terminal settings and set raw mode
#else
    if (tcgetattr(0, &g_old_tio) != 0) return;
    set_raw(1);
#endif
    atexit(term_shutdown);                  // restored when the program ends normally
    signal(SIGINT, on_ctrl_c);              // and on Ctrl+C
    g_active = 1;
    fputs("\x1b[?1049h\x1b[?25l\x1b[2J", stdout);   // separate screen, hidden cursor, clear
    fflush(stdout);
}

void term_shutdown(void) {
    // if the terminal is not active, do nothing
    if (!g_active) return;

    // restore the terminal settings and show the cursor
    g_active = 0;
    fputs("\x1b[?25h\x1b[?1049l", stdout);          // cursor back, old screen back
    fflush(stdout);
#ifdef _WIN32
    SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), g_old_out_mode);
#else
    set_raw(0);
#endif
}

int  term_is_interactive(void) {
    // is input and output a terminal?
    return MW_ISATTY(0) && MW_ISATTY(1);
}

static void on_ctrl_c(int sig) {
    (void)sig;
#ifdef _WIN32
    term_shutdown();
#else
    /* Avoid stdio locks if SIGINT interrupts a draw. */
    if (g_active) {
        static const char reset[] = "\x1b[?25h\x1b[?1049l";
        tcsetattr(STDIN_FILENO, TCSANOW, &g_old_tio);
        ssize_t sent = write(STDOUT_FILENO, reset, sizeof reset - 1);
        (void)sent;
    }
#endif
    _Exit(130);
}

void term_get_size(int *cols, int *rows) {
    // initialize columns and rows to default values
    int c = 80, r = 24;
#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO info;

    // get the console screen buffer info and
    // calculate the number of columns and rows
    if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
        c = info.srWindow.Right - info.srWindow.Left + 1;
        r = info.srWindow.Bottom - info.srWindow.Top + 1;
    }
#else
    struct winsize ws;

    // get the window size using ioctl and
    // check if the number of columns and rows is valid
    if (ioctl(1, TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0 && ws.ws_row > 0) {
        c = ws.ws_col;
        r = ws.ws_row;
    }
#endif
    // set the output parameters if they are not NULL
    if (cols) *cols = c;
    if (rows) *rows = r;

}

int  term_poll_key(void) {

#ifdef _WIN32
    // return -1 if no key is waiting
    if (!_kbhit()) return -1;
    int ch = _getch();
    if (ch == 0 || ch == 0xE0) { _getch(); return -1; }   // arrow / function key: ignore
    return ch;
#else
    // else, read a single char from stdin and return it as an int
    unsigned char c;
    return read(0, &c, 1) == 1 ? (int)c : -1;
#endif

}

// wait for a key or the time
void term_wait_ms(unsigned ms) { mw_sleep_ms(ms); }

void term_put_line(int row, const char *text) {
    if (row < 1 || row > MW_MAX_SCREEN_ROWS) return;
    printf("\x1b[%d;1H%s\x1b[K", row, text);        // go to the row, write, clear the rest
}

void term_clear_below(int first_row) {
    // get the number of columns and rows of the terminal
    int cols, rows;
    term_get_size(&cols, &rows);

    // limit the number of rows to MW_MAX_SCREEN_ROWS
    if (rows > MW_MAX_SCREEN_ROWS) rows = MW_MAX_SCREEN_ROWS;

    // clear the lines from first_row to the last row
    for (int r = first_row < 1 ? 1 : first_row; r <= rows; r++) term_put_line(r, "");
}

void term_invalidate(void) { fputs("\x1b[2J", stdout); }    // clear the whole screen

// flush the output buffer to the terminal
void term_flush(void) { fflush(stdout); }

int term_read_line(int row, const char *prompt, char *buf, size_t cap) {
    // initialize the buffer to an empty string
    buf[0] = '\0';
    if (!g_active) return fgets(buf, (int)cap, stdin) != NULL;      // not a terminal: plain input
#ifndef _WIN32
    set_raw(0);                             // normal typing (echo, backspace, Enter)
#endif
    printf("\x1b[%d;1H\x1b[K%s\x1b[?25h", row, prompt);             // prompt, show the cursor
    fflush(stdout);

    // read a line from stdin and remove the trailing newline or carriage return
    int ok = fgets(buf, (int)cap, stdin) != NULL;
    size_t n = strlen(buf);

    // remove trailing newline or carriage return characters from the buffer
    while (n && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
    fputs("\x1b[?25l", stdout);
#ifndef _WIN32
    set_raw(1);            // restore raw mode for further input
#endif
    return ok;            // return whether the read was successful
}

// "[#####.....]": '#' for the filled part, '.' for the rest
void term_progress_bar(char *dst, size_t cap, double fraction, int width) {
    if (fraction < 0) fraction = 0;
    if (fraction > 1) fraction = 1;
    int filled = (int)(fraction * width + 0.5);
    size_t o = 0;
    if (cap < (size_t)width + 3) { if (cap) dst[0] = '\0'; return; }
    dst[o++] = '[';
    for (int i = 0; i < width; i++) dst[o++] = i < filled ? '#' : '.';
    dst[o++] = ']';
    dst[o] = '\0';
}
